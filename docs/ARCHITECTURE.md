# Architecture — The Magician Engine

## 1. Core Invariants

- **Pure C++20 Bitboards:** All board representation and future move generation are built from scratch on 64-bit integer bitboards (`std::uint64_t`) with zero external dependencies.
- **Zero ML / NNUE Merging:** No neural-network weights, external model files, or ML runtimes are merged into the engine. All evaluation is handcrafted, fast, and inspectable.
- **Low-End CPU Baseline:** Designed to compile cleanly with `g++ -O3 -march=native -std=c++20` and run comfortably on modest CPUs and constrained RAM.

## 2. Current Module Layout (`v1.0.0-skeleton`)

| File | Responsibility |
| --- | --- |
| `src/types.hpp` | Core primitive types (`Bitboard`, `Score`), enums (`Color`, `PieceType`, `Piece`, `Square`), mate/score bounds, `EngineConfig`, and low-memory TT cap constants. |
| `main.cpp` | Minimal UCI/CLI loop handling `uci`, `isready`, `setoption name Hash value <MB>` (strict `std::from_chars` parsing and clamping), `quit`, and clean EOF exit. |

Planned future modules (deferred beyond v1.0): `bitboard.hpp`, `position.hpp`, `movegen.hpp`, `tt.hpp`, `eval.hpp`, `search.hpp`, and `perft.hpp`.

## 3. "Alien Chess" Tactical Heuristics (Planned)

The Magician is intentionally biased toward dynamic, unconventional, high-initiative play rather than overly cautious material counting:

- **Activity & Mobility Multipliers:** Non-linear bonuses for active knights, open-file rooks, and unblocked diagonals targeting the opponent's camp.
- **Initiative & Tempo Compensation:** Evaluates side-to-move attacking momentum so giving up tempo or a pawn to open lines is not prematurely pruned.
- **Dynamic Piece Valuation:** Adjusts effective piece value based on proximity to the enemy King zone and tactical tension.

## 4. King-Hunt & Sacrifice Bias (Planned)

- **King-Zone Attack Weighting:** Counts distinct attackers and weighted pressure around the enemy King's shelter squares (pawn shield cracks, open/semi-open files).
- **Sacrifice Tolerance in Search:** Future quiescence/search extensions will selectively preserve forcing checks, captures near the enemy King, and promising sacrifices against early reduction (cautious LMR on King-hunt lines).
- **Anti-Stalemate / Anti-Passivity Pressure:** Slightly penalizes passive shuffling when attacking resources remain on the board.

## 5. Shortest-Mate Scoring

Mate scores encode distance-to-mate in plies using the constants in `src/types.hpp`:

- `kScoreMate = 31000`
- `mate_in(ply)  = kScoreMate - ply` (higher score for **faster** forced mates)
- `mated_in(ply) = -kScoreMate + ply` (prefers **delaying** unavoidable mates)
- `kScoreInf  = 32000` (strictly greater than all mate scores)

This guarantees that among multiple forced mates, the search always selects the shortest path to checkmate.

## 6. Low-End CPU & Memory Budget

- **Default TT Cap:** `kDefaultHashMB = 16` MB, clamped to `[kMinHashMB = 1, kMaxHashMB = 32]` MB in the v1.0 skeleton.
- **No Unbounded Allocations:** UCI `Hash` values are parsed strictly with `std::from_chars` and clamped before any table allocation is introduced in later milestones.
- **Cache-Friendly Design Goal:** Keep board state and future TT entries compact (power-of-two sizing, minimal pointer chasing) to maximize throughput on low-end CPUs with small L1/L2 caches.
