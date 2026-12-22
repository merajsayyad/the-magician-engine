# Architecture — The Magician Chess (Android APK Only)

> Offline-first **Android APK** companion app for **The Magician Engine `v1.5.0`**.  
> **Scope:** Android APK **only** (desktop window / Tauri desktop targets dropped).  
> Core C++20 engine files (`src/`, `tests/`, `main.cpp`, `Makefile`) remain **strictly read-only** and isolated from the app layer.

## 1. Tech Stack (Offline-First, Android APK)
- **App Shell:** **Tauri v2 Mobile (Android)** producing a signed/debug **`.apk`** (`arm64-v8a` primary, `armeabi-v7a` optional for older devices). No desktop window targets.
- **Frontend UI:** **TypeScript + Vite + Preact** with clean CSS custom-property theme tokens (mobile-first portrait & landscape, `>= 44×44dp` touch targets, `env(safe-area-inset-*)`).
- **Native Engine Bridge:** Android native subprocess / NDK-packaged bridge spawning the unmodified `magician` UCI engine binary over `stdin`/`stdout` (compiled with Android NDK `clang++ -O3 -std=c++20`, zero edits to core C++20 sources).
- **Rules Layer (UI-side):** Lightweight TypeScript chess rules helper (planned) for SAN/FEN/PGN handling without modifying the C++20 engine.
- **Offline Storage:** Android app-private storage (`filesDir`) JSON config for engine registry, `Hash` cap preference (`1–32 MB`), and theme choice.

## 2. Process Boundaries
```text
┌──────────────────────────────┐   Android Bridge   ┌──────────────────────────────┐     stdin / stdout (UCI)     ┌──────────────────────┐
│  WebView UI (app/src/)       │ ◄────────────────► │  Tauri v2 Android Host       │ ◄──────────────────────────► │  libmagician.so      │
│  Preact + TS + Theme Tokens  │   typed commands   │  (app/src-tauri/)            │   uci / position / go / stop │  Unmodified C++20    │
│  Engine Selector / Editor /  │   & event streams  │  Single-flight queue &       │   info / bestmove / readyok  │  v1.5.0 Engine       │
│  Analysis / Eval Bar         │                    │  crash-recovery fallback     │                              │  (1–32 MB Hash cap)  │
└──────────────────────────────┘                    └──────────────────────────────┘                              └──────────────────────┘
```

## 3. Core Invariants
- Zero ML/NNUE merging, zero cloud/server analysis, zero network sockets or telemetry.
- **The Magician `v1.5.0`** is pinned at registry index `0` and selected by default.
- `Hash` option is strictly clamped to **`1–32 MB` (default `16 MB`)** for low-end Android RAM budgets.
- Clean-room UX: original layout, tokens, and code — zero assets/branding copied from third-party chess apps.
