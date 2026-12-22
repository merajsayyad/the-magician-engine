# Game Analysis Workflow — The Magician Chess (Android APK)

## 1. Evaluation Bar & Shortest-Mate Formatting
- Compact vertical eval bar anchored immediately left of the board (`8px` portrait, `12px` landscape), flipping with board orientation.
- **Score normalization:** UCI scores are side-to-move relative; normalize once in the bridge/store to White's perspective before display.
- **Display format:** Centipawn readout (`+1.42`, `-0.85`, `0.00`) with `tabular-nums`, or exact shortest-mate badge (`M3` for White mating in 3, `-M2` for Black mating in 2).

## 2. Principal Variation (PV) & Move List
- Horizontally scrollable, tap-friendly PV chip strip showing `depth`, `score`, `nodes/NPS`, and SAN moves converted from UCI.
- Tapping a PV move previews that position with a **`Return to game`** chip.
- Scrollable 2-column SAN move list with sticky touch transport controls (`|<`, `<`, `>`, `>|`, `Analyze`/`Stop`).

## 3. Search Controls & Stop/Resume State Machine
- Modes: `Infinite` | `Fixed Depth` (`1–40`) | `Move Time` (ms / presets `1s`, `3s`, `5s`, `10s`).
- `Hash` slider strictly clamped **`1–32 MB` (default `16 MB`)** for **The Magician `v1.5.0`**.
- **Single-flight UCI queue:** Rapid move scrubbing sends `stop` → waits for `bestmove` → sends `position` → sends `go`, discarding stale `info` lines keyed by `analysisId`.

## 4. PGN Import / Export (Android)
- Single-game import via textarea or Android document picker (`.pgn`, supporting `[FEN ...]` custom starts) with inline parser errors.
- Export formatted PGN with optional engine eval comments, copy-to-clipboard button, and Android share/save `.pgn`.
