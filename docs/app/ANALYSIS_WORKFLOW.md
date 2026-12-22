# Game Analysis Workflow — The Magician Chess

## 1. Evaluation Bar & Shortest-Mate Formatting
- Vertical eval bar anchored immediately left of the board (`12–16px` desktop, `8px` mobile), flipping with board orientation.
- **Score normalization:** UCI scores are side-to-move relative; normalize once in the bridge/store to White's perspective before display.
- **Display format:** Centipawn readout (`+1.42`, `-0.85`, `0.00`) with `tabular-nums`, or exact shortest-mate badge (`M3` for White mating in 3, `-M2` for Black mating in 2).

## 2. Principal Variation (PV) & Move List
- Clickable PV strip showing `depth`, `score`, `nodes/NPS`, and SAN moves converted from UCI.
- Clicking a PV move previews that position with a **`Return to game`** chip.
- Scrollable 2-column SAN move list with First (`Home`), Prev (`←`), Next (`→`), Last (`End`) navigation.

## 3. Search Controls & Stop/Resume State Machine
- Modes: `Infinite` | `Fixed Depth` (`1–40`) | `Move Time` (ms / presets `1s`, `3s`, `5s`, `10s`).
- `Hash` slider strictly clamped **`1–32 MB` (default `16 MB`)** for **The Magician `v1.5.0`**.
- **Single-flight UCI queue:** Rapid move scrubbing sends `stop` → waits for `bestmove` → sends `position` → sends `go`, discarding stale `info` lines keyed by `analysisId`.

## 4. PGN Import / Export
- Single-game import via textarea or `.pgn` file picker (supporting `[FEN ...]` custom starts) with inline parser errors.
- Export formatted PGN with optional engine eval comments, copy button, and `.pgn` download.
