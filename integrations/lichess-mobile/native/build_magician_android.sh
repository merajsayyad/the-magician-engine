#!/usr/bin/env bash
set -euo pipefail

# Cross-compiles the unmodified MIT-licensed The Magician Engine
# into <abi>/libmagician.so for Android subprocess UCI execution.
#
# Usage:
#   NDK_HOME=/path/to/ndk ./build_magician_android.sh <lichess-mobile-dir> [arm64-v8a|x86_64|all]

if [[ $# -lt 1 || $# -gt 2 ]]; then
  echo "Usage: $0 <lichess-mobile-dir> [arm64-v8a|x86_64|all]" >&2
  exit 1
fi

TARGET_DIR="$1"
ABI="${2:-arm64-v8a}"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
NDK="${NDK_HOME:-${ANDROID_NDK_HOME:-}}"

if [[ -z "$NDK" ]]; then
  echo "ERROR: Set NDK_HOME or ANDROID_NDK_HOME before running." >&2
  exit 1
fi

build_abi() {
  local abi="$1"
  local compiler_bin=""

  case "$abi" in
    arm64-v8a)
      compiler_bin="aarch64-linux-android24-clang++"
      ;;
    x86_64)
      compiler_bin="x86_64-linux-android24-clang++"
      ;;
    *)
      echo "ERROR: Unsupported ABI '$abi'. Expected arm64-v8a, x86_64, or all." >&2
      exit 1
      ;;
  esac

  local clang="${NDK}/toolchains/llvm/prebuilt/linux-x86_64/bin/${compiler_bin}"
  if [[ ! -x "$clang" ]]; then
    echo "ERROR: NDK compiler not found at $clang" >&2
    exit 1
  fi

  local out_dir="${TARGET_DIR}/android/app/src/main/jniLibs/${abi}"
  mkdir -p "$out_dir"

  "$clang" \
    -O3 -std=c++20 -pthread -static-libstdc++ -fPIE -pie \
    -Wall -Wextra -Wpedantic \
    "${REPO_ROOT}/main.cpp" \
    -o "${out_dir}/libmagician.so"

  ls -lh "${out_dir}/libmagician.so"
  echo "Built unmodified The Magician Engine (${abi}) -> ${out_dir}/libmagician.so"
}

case "$ABI" in
  arm64-v8a|x86_64)
    build_abi "$ABI"
    ;;
  all)
    build_abi "arm64-v8a"
    build_abi "x86_64"
    ;;
  *)
    echo "ERROR: Unsupported ABI '$ABI'. Expected arm64-v8a, x86_64, or all." >&2
    exit 1
    ;;
esac
