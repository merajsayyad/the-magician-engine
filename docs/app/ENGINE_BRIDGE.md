# Engine Bridge & Registry — The Magician Chess

## 1. Engine Registry Schema
Ordered local JSON registry stored in OS app-data dir:
- Index `0` (immutable default): **The Magician (`v1.5.0`)**, `builtIn: true`, `protocol: "uci"`, `defaultHashMb: 16`, `minHashMb: 1`, `maxHashMb: 32`.
- Optional user-added external UCI engines: specify local binary path, probe `uci` → `uciok` with timeout, parse `id name` and `option` lines defensively, allow remove/reorder of non-default entries.

## 2. UCI Command Sequence
1. Spawn binary over `stdin`/`stdout` (zero network sockets, zero FFI edits to core engine).
2. Send `uci` → await `uciok` → parse `id name`, `id author`, and `option` spin bounds.
3. Send `setoption name Hash value <MB>` (clamped `[1, 32]` for The Magician `v1.5.0`).
4. Send `isready` → await `readyok`.
5. On analysis: `position startpos|fen <FEN> [moves ...]` → `go depth <N> | movetime <ms> | infinite`.
6. Stream parsed `info` lines (`depth`, `score cp|mate`, `nodes`, `time`, `pv`) to UI as typed IPC events.
7. On cancel/scrub: `stop` → wait for `bestmove` before issuing the next `position`/`go`.
8. On shutdown: `quit` with graceful process termination fallback.

## 3. Error & Fallback Handling
- If an external UCI binary fails handshake, times out, or crashes unexpectedly, display an inline warning banner and **automatically fall back to The Magician `v1.5.0`**.
- Never pass tokens, secrets, or shell-interpolated arguments when spawning engine processes.
