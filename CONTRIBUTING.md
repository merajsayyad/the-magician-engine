# Contributing to The Magician Engine

Thank you for your interest in contributing to **The Magician Engine**!

## Project Principles

- **Pure C++20, Zero External Dependencies:** Keep the core engine self-contained and buildable with a standard C++20 compiler (`g++ -O3 -march=native -std=c++20`).
- **No ML/NNUE Merging:** Contributions that introduce NNUE weights or external ML model dependencies are out of scope.
- **Low-End CPU Respect:** Keep data structures compact, cache-friendly, and mindful of the 16–32 MB default transposition table budget.
- **Security & Secret Hygiene:** Never commit tokens, API keys, private keys, `.env` files, or compiled binaries.

## How to Contribute

1. Fork the repository and create a feature branch from `main`.
2. Keep pull requests focused and minimal.
3. Build cleanly with zero warnings:
   ```bash
   make clean && make
   ```
4. Verify the UCI handshake still behaves cleanly:
   ```bash
   printf "uci\nisready\nsetoption name Hash value 16\nquit\n" | ./magician
   ```
5. Run `make clean` before committing so build artifacts are not left behind.
6. Use clear commit messages (for example: `feat: add legal pawn movegen`, `fix: clamp negative Hash option`, `docs: update roadmap milestones`).

## License

By contributing, you agree that your contributions will be licensed under the repository's **MIT License** (see [`LICENSE`](LICENSE)).
