# Security Policy

## Scope & Execution Posture

**The Magician Engine** is a local, offline C++20 command-line chess engine implementing the UCI protocol over standard input/output (`stdin`/`stdout`). It:

- Opens **no** network sockets and performs **no** telemetry or remote calls.
- Loads **no** external ML/NNUE weight files in v1.0.
- Strictly validates and clamps UCI `Hash` option inputs (`1–32 MB` in the v1.0 skeleton) to prevent unbounded memory allocation or undefined behavior.

## Zero-Secret Repository Policy

Never commit or post secrets, Personal Access Tokens (PATs), SSH private keys, or `.env` files in commits, issues, pull requests, or logs.

## Reporting a Vulnerability

If you discover a security issue (for example, a parser crash, memory-safety bug, or integer overflow in UCI command handling):

1. **Do not** disclose it in a public issue before a fix is available.
2. Report it privately using **GitHub Security Advisories** on the repository (`Security → Report a vulnerability`) or by contacting the repository maintainer directly.
3. Include a minimal reproduction input (such as the exact UCI command sequence) and your compiler/platform details.

We will acknowledge reports and work toward a timely fix and disclosure.
