# The Magician Engine

A pure **C++20 bitboard chess engine** built from scratch with **zero ML/NNUE merging** and zero external dependencies. The Magician is designed for low-end CPU execution, sacrificial **"Alien Chess"** tactics, King-hunt initiative, and shortest-mate search.

> **Status:** `v1.0.0-skeleton` — repository foundation, governance docs, architecture spec, and compilable UCI handshake skeleton. **v1.0 is not the end of the project**; full legal move generation, search, and tactical evaluation follow in upcoming milestones (see [`docs/ROADMAP.md`](docs/ROADMAP.md)).

## Design Goals

- **Pure C++20 Bitboards:** No NNUE weights, no ML model merging, no third-party libraries.
- **Low-End CPU & RAM Friendly:** Single-threaded baseline with a clamped low-memory transposition table (`Hash` default `16 MB`, capped at `32 MB` for the v1.0 skeleton).
- **Alien Chess Philosophy:** Prioritizes piece activity, initiative, sacrificial compensation, and King-hunt pressure over passive static material.
- **Shortest-Mate Scoring:** Uses distance-to-mate scoring (`kScoreMate - ply` / `-kScoreMate + ply`) to prefer the fastest forced mates.

See [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) for the full design specification.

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
└── src/
    └── types.hpp
```

## Build Instructions

Requirements: `g++` (C++20 support, e.g., GCC 13+) and `make`.

```bash
make
```

Or compile directly:

```bash
g++ -O3 -march=native -std=c++20 -Wall -Wextra -Wpedantic main.cpp -o magician
```

For portable binaries across older CPUs, override `ARCH`:

```bash
make ARCH="-march=x86-64"
```

To remove build artifacts:

```bash
make clean
```

## Quick UCI Handshake Test

```bash
printf "uci\nisready\nsetoption name Hash value 16\nisready\nquit\n" | ./magician
```

Expected output:

```text
id name The Magician 1.0.0-skeleton
id author The Magician Contributors
option name Hash type spin default 16 min 1 max 32
uciok
readyok
readyok
```

## Supported UCI Commands (`v1.0.0-skeleton`)

| Command | Behavior |
| --- | --- |
| `uci` | Prints engine identification, `Hash` option range, and `uciok`. |
| `isready` | Replies `readyok`. |
| `setoption name Hash value <MB>` | Strictly parses `<MB>` and clamps it to `[1, 32]` (default `16`). Invalid or out-of-range values never crash or allocate unbounded memory. |
| `quit` | Exits cleanly with status `0`. |

EOF on `stdin` also exits cleanly with status `0`.

## Local Git Init & Public GitHub Push

Use GitHub CLI (`gh auth login`) or SSH—**never** pass Personal Access Tokens (PATs) in CLI arguments, remote URLs, or documentation.

### Option A: GitHub CLI (Recommended)

```bash
gh auth login
git init -b main
git add .
git commit -m "chore: initialize The Magician Engine v1.0 skeleton"
gh repo create the-magician-engine --public --source=. --remote=origin --push
```

### Option B: SSH

```bash
git init -b main
git add .
git commit -m "chore: initialize The Magician Engine v1.0 skeleton"
git remote add origin git@github.com:<your-username>/the-magician-engine.git
git push -u origin main
```

## Contributing

Please read [`CONTRIBUTING.md`](CONTRIBUTING.md) and [`CODE_OF_CONDUCT.md`](CODE_OF_CONDUCT.md) before opening issues or pull requests. For security issues, see [`SECURITY.md`](SECURITY.md).

## License

This project is open source and licensed under the **MIT License** — see [`LICENSE`](LICENSE) for details.
