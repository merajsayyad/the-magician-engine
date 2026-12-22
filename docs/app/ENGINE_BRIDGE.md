# Engine Bridge & Registry — The Magician Chess (Android APK)

## 1. Android APK Packaging Strategy
- **Target:** Android APK **only** (no desktop sidecar/window builds).
- Compile the unmodified C++20 **The Magician `v1.5.0`** engine (`main.cpp` + `src/*.hpp`) using the **Android NDK** (`-O3 -std=c++20 -pthread`) for **`arm64-v8a`** (and optional `armeabi-v7a`).
- Bundle the executable inside Android `jniLibs/<abi>/libmagician.so` (with executable permissions preserved via Android packaging `extractNativeLibs` when launching via subprocess) so it runs strictly inside the app sandbox over `stdin`/`stdout` UCI.
- **No modifications** to core engine C++20 sources are required.

## 2. Engine Registry Schema
Ordered local JSON registry stored in Android app-private `filesDir`:
- Index `0` (immutable default): **The Magician (`v1.5.0`)**, `builtIn: true`, `protocol: "uci"`, `defaultHashMb: 16`, `minHashMb: 1`, `maxHashMb: 32`.
- Optional user-imported external UCI engines: validate Android ABI compatibility, probe `uci` → `uciok` with timeout, parse `id name` and `option` lines defensively, allow remove/reorder of non-default entries.

## 3. UCI Command Sequence
1. Spawn `libmagician.so` over `stdin`/`stdout` (zero network sockets, zero shell interpolation).
2. Send `uci` → await `uciok` → parse `id name`, `id author`, and `option` spin bounds.
3. Send `setoption name Hash value <MB>` (clamped `[1, 32]` for The Magician `v1.5.0`).
4. Send `isready` → await `readyok`.
5. On analysis: `position startpos|fen <FEN> [moves ...]` → `go depth <N> | movetime <ms> | infinite`.
6. Stream parsed `info` lines (`depth`, `score cp|mate`, `nodes`, `time`, `pv`) to WebView as typed IPC events (`uci-line`).
7. On cancel/scrub: `stop` → wait for `bestmove` before issuing the next `position`/`go`.
8. On app pause/destroy: `quit` with timed `kill()`/`wait()` fallback to avoid zombie processes or battery drain.

## 4. Error & Fallback Handling
- If an external UCI binary fails handshake, times out, or crashes unexpectedly, display an inline warning banner and **automatically fall back to The Magician `v1.5.0`**.
- Never pass tokens, secrets, or shell-interpolated arguments when spawning engine processes.
