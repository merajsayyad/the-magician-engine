# Architecture — The Magician Chess

> Companion desktop application for **The Magician Engine `v1.5.0`**.  
> Core C++20 engine files (`src/`, `tests/`, `main.cpp`, `Makefile`) remain **strictly read-only** and isolated from the app layer.

## 1. Tech Stack (Offline-First, Lightweight)
- **App Shell:** **Tauri v2** (Rust host process + native OS WebView; far lighter than Electron with zero engine pollution).
- **Frontend UI:** **TypeScript + Vite + Preact** with clean CSS custom-property theme tokens (responsive Desktop 3-column → Mobile `< 768px`).
- **Engine Bridge:** Async Rust `stdin`/`stdout` subprocess manager spawning the unmodified `magician` UCI binary and streaming typed IPC events (`info`, `bestmove`, `ready`, `error`) to the UI.
- **Rules Layer (UI-side):** Lightweight TypeScript chess rules helper (e.g., `chessops` / `chess.js`) planned for SAN/FEN/PGN handling without modifying the C++20 engine.
- **Offline Storage:** Local OS app-data JSON file storing engine registry, `Hash` cap preference (`1–32 MB`), and theme choice.

## 2. Process Boundaries
```text
┌──────────────────────────────┐     Tauri IPC      ┌──────────────────────────────┐     stdin / stdout (UCI)     ┌──────────────────────┐
│  Frontend (app/src/)         │ ◄────────────────► │  Rust Host (app/src-tauri/)  │ ◄──────────────────────────► │  magician (v1.5.0)   │
│  Preact + TS + Theme Tokens  │   typed commands   │  Async UCI Process Manager   │   uci / position / go / stop │  Unmodified C++20    │
│  Engine Selector / Editor /  │   & event streams  │  Single-flight queue &       │   info / bestmove / readyok  │  Bitboard Engine     │
│  Analysis / Eval Bar         │                    │  crash-recovery fallback     │                              │  (1–32 MB Hash cap)  │
└──────────────────────────────┘                    └──────────────────────────────┘                              └──────────────────────┘
```

## 3. Core Invariants
- Zero ML/NNUE merging, zero cloud/server analysis, zero network sockets or telemetry.
- **The Magician `v1.5.0`** is pinned at registry index `0` and selected by default.
- `Hash` option is strictly clamped to **`1–32 MB` (default `16 MB`)** for The Magician.
- Clean-room UX: original layout, tokens, and code — zero assets/branding copied from third-party chess apps.
