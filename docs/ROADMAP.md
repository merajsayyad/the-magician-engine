# Roadmap — The Magician Engine

> **Note:** **v1.0 is not the end of the project.** It establishes a clean, compilable, open-source foundation and architecture contract for iterative engine development.

## v1.0 — Foundation Skeleton (Current)
- Open-source MIT governance files (`LICENSE`, `README.md`, `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`, `SECURITY.md`, `.gitignore`)
- Architecture & roadmap documentation (`docs/ARCHITECTURE.md`, `docs/ROADMAP.md`)
- `Makefile` targeting `g++ -O3 -march=native -std=c++20`
- Minimal C++20 bitboard type definitions (`src/types.hpp`)
- Minimal UCI handshake loop (`main.cpp`) with strictly clamped low-memory `Hash` option (`1–32 MB`, default `16 MB`)

## v1.1 — Bitboards, Position & Legal Movegen
- Attack tables (knights, kings, pawns) and slider attack generation (magic/kindergarten bitboards)
- `Position` state with FEN parsing and make/unmake move stack
- Full legal move generation including castling, en passant, and promotions
- `perft` verification suite against standard benchmark positions

## v1.2 — Core Search & Shortest-Mate Finding
- Iterative deepening alpha-beta negamax with principal variation tracking
- Quiescence search (captures and forcing checks)
- Shortest-mate distance adjustment and checkmate/stalemate detection
- Basic UCI `position`, `go depth`, `go movetime`, and `stop` handling

## v1.3 — "Alien Chess" Tactical Evaluation & King-Hunt Bias
- Piece-square tables and tapered middlegame/endgame evaluation
- King-zone attack weighting and pawn-shield damage scoring
- Mobility, open-file control, and sacrificial initiative compensation
- Selective search extensions for forcing King-hunt checks and captures

## v1.4 — Transposition Table & Time Management
- Fixed-budget, power-of-two Zobrist-keyed transposition table honoring the `Hash` cap
- Move ordering (TT move, MVV-LVA, killers, history heuristic)
- Lightweight clock management and low-memory eviction policy

## v1.5 — Benchmarking & Low-End CPU Tuning
- NPS profiling and cache-locality optimization on constrained CPUs
- Tactical puzzle suite focused on sacrifices and shortest-mate positions
- Regression testing and portable release build targets (`ARCH` overrides)
