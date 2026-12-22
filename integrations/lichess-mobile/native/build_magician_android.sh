#!/usr/bin/env bash
set -euo pipefail

# Cross-compiles the unmodified MIT-licensed The Magician Engine v1.5.0
# into arm64-v8a/libmagician.so for Android subprocess UCI execution.
#
# Usage:
#   NDK_HOME=/path/to/ndk ./build_magician_android.sh /path/to/lichess-mobile

if [[ $# -ne 1 ]]; then
  echo "Usage: $0 <lichess-mobile-dir>" >&2
  exit 1
fi

TARGET_DIR="$1"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
NDK="${NDK_HOME:-${ANDROID_NDK_HOME:-}}"

if [[ -z "$NDK" ]]; then
  echo "ERROR: Set NDK_HOME or ANDROID_NDK_HOME before running." >&2
  exit 1
fi

CLANG="${NDK}/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android24-clang++"
if [[ ! -x "$CLANG" ]]; then
  echo "ERROR: NDK compiler not found at $CLANG" >&2
  exit 1
fi

OUT_DIR="${TARGET_DIR}/android/app/src/main/jniLibs/arm64-v8a"
mkdir -p "$OUT_DIR"

"$CLANG" \
  -O3 -std=c++20 -pthread -static-libstdc++ -fPIE -pie \
  -Wall -Wextra -Wpedantic \
  "${REPO_ROOT}/main.cpp" \
  -o "${OUT_DIR}/libmagician.so"

ls -lh "${OUT_DIR}/libmagician.so"
echo "Built unmodified The Magician v1.5.0 -> ${OUT_DIR}/libmagician.so"
