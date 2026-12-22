# The Magician Engine

A pure **C++20 bitboard chess engine** built from scratch with **zero ML/NNUE merging** and zero external dependencies. The Magician is designed for low-end CPU execution, sacrificial **"Alien Chess"** tactics, King-hunt initiative, and shortest-mate search.

> **Status:** `v1.5.0` — Complete classical UCI chess engine featuring bitboard movegen (`perft`-verified), iterative deepening alpha-beta negamax with quiescence search and shortest-mate distance scoring, tapered "Alien Chess" evaluation with King-hunt extensions, Zobrist-keyed Transposition Table (`1–32 MB`, default `16 MB`), killer/history move ordering, UCI clock management, tactical puzzle suite, and deterministic benchmark harness.

## Design Goals

- **Pure C++20 Bitboards:** 100% original code from scratch. No NNUE weights, no ML model merging, no third-party libraries.
- **Low-End CPU & RAM Friendly:** Single-threaded baseline, zero heap allocation in search hot paths, compact 16-byte `TTEntry`, clamped low-memory `Hash` (`1–32 MB`, default `16 MB`).
- **Alien Chess Evaluation:** Tapered MG/EG PSTs, king-zone attack weighting, pawn-shield damage, safe/active mobility, open/semi-open rook files, tempo, and bounded initiative compensation.
- **Shortest-Mate Scoring:** Uses distance-to-mate scoring (`kScoreMate - ply` / `-kScoreMate + ply`) normalized cleanly across TT round-trips to prefer the fastest forced mates.

See [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) and [`docs/ROADMAP.md`](docs/ROADMAP.md) for full details.

## Repository Structure

```text
.
├── .gitignore
├── CODE_OF_CONDUCT.md
├── CONTRIBUTING.md
├── LICENSE
├── Makefile
├── README.md
├── SECURITY.md
├── docs/
│   ├── ARCHITECTURE.md
│   └── ROADMAP.md
├── main.cpp
├── src/
│   ├── bitboard.hpp
│   ├── eval.hpp
│   ├── movegen.hpp
│   ├── perft.hpp
│   ├── position.hpp
│   ├── search.hpp
│   ├── tt.hpp
│   └── types.hpp
└── tests/
    ├── bench_suite.cpp
    ├── eval_suite.cpp
    ├── perft_suite.cpp
    ├── search_suite.cpp
    ├── tactics_suite.cpp
    └── tt_suite.cpp
```

## Build Instructions

Requirements: `g++` (C++20 support, e.g., GCC 13+) and `make`.

```bash
make
```

Or compile directly:

```bash
g++ -O3 -march=native -std=c++20 -Wall -Wextra -Wpedantic -pthread main.cpp -o magician
```

For portable builds across CPUs, override `ARCH`:

```bash
make ARCH="-march=x86-64"   # x86-64 portable
make ARCH=""                # host-generic fallback (e.g., ARM64/portable)
```

To remove build artifacts:

```bash
make clean
```

## Test & Benchmark Suites

```bash
make test           # v1.1 Perft benchmarks (Startpos, Kiwipete, Pos 3-6) & 17 invalid FEN checks
make test-search    # v1.2 M1/M2, shortest-mate, stalemate, qsearch, pre-stop
make test-eval      # v1.3 Symmetry, phase, pawn-shield, king-hunt, rook files, mobility, clamp
make test-tt        # v1.4 Zobrist, TT bounds/resize/clamp, mate-score normalization
make test-tactics   # v1.5 Tactical & shortest-mate puzzle suite
make bench          # v1.5 Deterministic multi-position NPS benchmark
```

## Supported UCI Commands

| Command | Behavior |
| --- | --- |
| `uci` | Prints `id name The Magician 1.5.0`, `id author`, `Hash` option (`1–32 MB`), and `uciok`. |
| `isready` | Replies `readyok`. |
| `setoption name Hash value <MB>` | Strictly parses `<MB>`, clamps to `[1, 32]` (default `16`), and resizes TT safely. |
| `position startpos\|fen <...> [moves ...]` | Loads position and applies legal UCI moves atomically. |
| `go depth <N>` / `go movetime <ms>` | Runs async alpha-beta search and emits `info` + `bestmove <uci>`. |
| `go wtime <ms> btime <ms> [winc <ms> binc <ms>] [movestogo <n>]` | Allocates safe per-move clock budget and searches. |
| `stop` | Cooperatively aborts the active search and joins cleanly. |
| `quit` | Exits cleanly with status `0`. |

EOF on `stdin` also exits cleanly with status `0`.

## Contributing & Security

Please read [`CONTRIBUTING.md`](CONTRIBUTING.md), [`CODE_OF_CONDUCT.md`](CODE_OF_CONDUCT.md), and [`SECURITY.md`](SECURITY.md). Use `gh auth login` or SSH for GitHub authentication—**never** commit or pass Personal Access Tokens (PATs) in CLI args, URLs, or docs.

## License

This project is open source and licensed under the **MIT License** — see [`LICENSE`](LICENSE) for details.
