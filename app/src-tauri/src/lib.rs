use std::io::{BufRead, BufReader, Write};
use std::process::{Child, ChildStdin, Command, Stdio};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{self, RecvTimeoutError};
use std::sync::{Arc, Mutex};
use std::thread::{self, JoinHandle};
use std::time::{Duration, Instant};

use tauri::Emitter;

const MIN_HASH_MB: i32 = 1;
const MAX_HASH_MB: i32 = 32;
const DEFAULT_HASH_MB: i32 = 16;
const HANDSHAKE_TIMEOUT: Duration = Duration::from_secs(5);

struct EngineProcess {
    child: Child,
    stdin: ChildStdin,
    intentional_stop: Arc<AtomicBool>,
    reader_thread: Option<JoinHandle<()>>,
}

#[derive(Default)]
struct UciState {
    proc: Option<EngineProcess>,
}

fn terminate_process(mut proc: EngineProcess) {
    proc.intentional_stop.store(true, Ordering::Release);
    let _ = writeln!(proc.stdin, "quit");
    let _ = proc.stdin.flush();
    drop(proc.stdin);

    let deadline = Instant::now() + Duration::from_secs(2);
    loop {
        match proc.child.try_wait() {
            Ok(Some(_)) => break,
            Ok(None) if Instant::now() < deadline => thread::sleep(Duration::from_millis(25)),
            _ => {
                let _ = proc.child.kill();
                let _ = proc.child.wait();
                break;
            }
        }
    }

    if let Some(handle) = proc.reader_thread.take() {
        let _ = handle.join();
    }
}

impl Drop for UciState {
    fn drop(&mut self) {
        if let Some(proc) = self.proc.take() {
            terminate_process(proc);
        }
    }
}

fn wait_for_token(
    rx: &mpsc::Receiver<Option<String>>,
    expected: &str,
    deadline: Instant,
    id_name: &mut String,
) -> Result<(), String> {
    loop {
        let now = Instant::now();
        if now >= deadline {
            return Err(format!("UCI handshake timed out waiting for '{expected}'"));
        }
        match rx.recv_timeout(deadline - now) {
            Ok(Some(line)) => {
                let trimmed = line.trim();
                if let Some(rest) = trimmed.strip_prefix("id name ") {
                    *id_name = rest.to_string();
                }
                if trimmed == expected {
                    return Ok(());
                }
            }
            Ok(None) => {
                return Err(format!("UCI engine exited before sending '{expected}'"));
            }
            Err(RecvTimeoutError::Timeout) => {
                return Err(format!("UCI handshake timed out waiting for '{expected}'"));
            }
            Err(RecvTimeoutError::Disconnected) => {
                return Err(format!(
                    "UCI engine stdout disconnected before '{expected}'"
                ));
            }
        }
    }
}

#[tauri::command]
async fn start_engine(
    app: tauri::AppHandle,
    state: tauri::State<'_, Mutex<UciState>>,
    binary_path: String,
    hash_mb: Option<i32>,
) -> Result<String, String> {
    let old_proc = {
        let mut guard = state
            .lock()
            .map_err(|_| "UCI state lock poisoned".to_string())?;
        guard.proc.take()
    };
    if let Some(proc) = old_proc {
        let _ = tauri::async_runtime::spawn_blocking(move || terminate_process(proc)).await;
    }

    let clamped_hash = hash_mb
        .unwrap_or(DEFAULT_HASH_MB)
        .clamp(MIN_HASH_MB, MAX_HASH_MB);

    let (hs_tx, hs_rx) = mpsc::channel::<Option<String>>();
    let intentional_stop = Arc::new(AtomicBool::new(false));
    let reader_stop = Arc::clone(&intentional_stop);

    let mut child = Command::new(binary_path)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::null())
        .spawn()
        .map_err(|e| format!("Failed to spawn UCI engine: {e}"))?;

    let mut stdin = match child.stdin.take() {
        Some(s) => s,
        None => {
            let _ = child.kill();
            let _ = child.wait();
            return Err("Failed to capture engine stdin".to_string());
        }
    };
    let stdout = match child.stdout.take() {
        Some(s) => s,
        None => {
            let _ = child.kill();
            let _ = child.wait();
            return Err("Failed to capture engine stdout".to_string());
        }
    };

    let reader_thread = thread::spawn(move || {
        let mut reader = BufReader::new(stdout);
        let mut line = String::new();
        let mut handshake_active = true;
        let mut saw_uciok = false;
        loop {
            line.clear();
            match reader.read_line(&mut line) {
                Ok(0) | Err(_) => {
                    if handshake_active {
                        let _ = hs_tx.send(None);
                    }
                    if !reader_stop.load(Ordering::Acquire) {
                        let _ = app.emit("uci-exit", ());
                    }
                    break;
                }
                Ok(_) => {
                    let trimmed = line.trim().to_string();
                    if handshake_active {
                        if trimmed == "uciok" {
                            saw_uciok = true;
                        } else if saw_uciok && trimmed == "readyok" {
                            handshake_active = false;
                        }
                        if hs_tx.send(Some(trimmed.clone())).is_err() {
                            handshake_active = false;
                        }
                    } else if !trimmed.is_empty() {
                        let _ = app.emit("uci-line", trimmed);
                    }
                }
            }
        }
    });

    let deadline = Instant::now() + HANDSHAKE_TIMEOUT;
    let mut id_name = "The Magician 1.5.0".to_string();

    let (hs_result, stdin_back) = tauri::async_runtime::spawn_blocking(move || {
        let res = (|| -> Result<(), String> {
            writeln!(stdin, "uci").map_err(|e| e.to_string())?;
            stdin.flush().map_err(|e| e.to_string())?;
            wait_for_token(&hs_rx, "uciok", deadline, &mut id_name)?;

            writeln!(stdin, "setoption name Hash value {clamped_hash}")
                .map_err(|e| e.to_string())?;
            writeln!(stdin, "isready").map_err(|e| e.to_string())?;
            stdin.flush().map_err(|e| e.to_string())?;
            wait_for_token(&hs_rx, "readyok", deadline, &mut id_name)?;
            Ok(())
        })();
        (res.map(|_| id_name), stdin)
    })
    .await
    .map_err(|e| format!("Handshake task failed: {e}"))?;

    let final_id = match hs_result {
        Ok(name) => name,
        Err(err) => {
            let failed = EngineProcess {
                child,
                stdin: stdin_back,
                intentional_stop,
                reader_thread: Some(reader_thread),
            };
            let _ = tauri::async_runtime::spawn_blocking(move || terminate_process(failed)).await;
            return Err(err);
        }
    };

    let displaced = {
        let mut guard = state
            .lock()
            .map_err(|_| "UCI state lock poisoned".to_string())?;
        guard.proc.replace(EngineProcess {
            child,
            stdin: stdin_back,
            intentional_stop,
            reader_thread: Some(reader_thread),
        })
    };
    if let Some(old) = displaced {
        let _ = tauri::async_runtime::spawn_blocking(move || terminate_process(old)).await;
    }
    Ok(final_id)
}

#[tauri::command]
async fn analyze_position(
    state: tauri::State<'_, Mutex<UciState>>,
    fen: String,
    depth: Option<i32>,
    movetime_ms: Option<i64>,
) -> Result<(), String> {
    let mut guard = state
        .lock()
        .map_err(|_| "UCI state lock poisoned".to_string())?;
    let proc = guard
        .proc
        .as_mut()
        .ok_or_else(|| "Engine is not running".to_string())?;

    let _ = writeln!(proc.stdin, "stop");
    writeln!(proc.stdin, "position fen {}", fen.trim())
        .map_err(|e| format!("Failed to send position: {e}"))?;

    let clamped_depth = depth.unwrap_or(8).clamp(1, 40);
    if let Some(ms) = movetime_ms.filter(|v| *v >= 50) {
        writeln!(proc.stdin, "go depth {clamped_depth} movetime {ms}")
            .map_err(|e| format!("Failed to send go: {e}"))?;
    } else {
        writeln!(proc.stdin, "go depth {clamped_depth}")
            .map_err(|e| format!("Failed to send go: {e}"))?;
    }
    proc.stdin
        .flush()
        .map_err(|e| format!("Failed to flush go: {e}"))?;
    Ok(())
}

#[tauri::command]
async fn stop_engine(state: tauri::State<'_, Mutex<UciState>>) -> Result<(), String> {
    let mut guard = state
        .lock()
        .map_err(|_| "UCI state lock poisoned".to_string())?;
    if let Some(proc) = guard.proc.as_mut() {
        writeln!(proc.stdin, "stop").map_err(|e| format!("Failed to send stop: {e}"))?;
        proc.stdin
            .flush()
            .map_err(|e| format!("Failed to flush stop: {e}"))?;
    }
    Ok(())
}

#[tauri::command]
async fn shutdown_engine(state: tauri::State<'_, Mutex<UciState>>) -> Result<(), String> {
    let proc = {
        let mut guard = state
            .lock()
            .map_err(|_| "UCI state lock poisoned".to_string())?;
        guard.proc.take()
    };
    if let Some(proc) = proc {
        let _ = tauri::async_runtime::spawn_blocking(move || terminate_process(proc)).await;
    }
    Ok(())
}

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tauri::Builder::default()
        .manage(Mutex::new(UciState::default()))
        .invoke_handler(tauri::generate_handler![
            start_engine,
            analyze_position,
            stop_engine,
            shutdown_engine
        ])
        .run(tauri::generate_context!())
        .expect("error while running The Magician Chess");
}
