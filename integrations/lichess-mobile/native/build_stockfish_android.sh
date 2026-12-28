#!/usr/bin/env bash
set -euo pipefail

# Installs official Stockfish 19 (sf_19) as Android jniLibs/<abi>/libstockfish19.so.
#
# Usage:
#   ./build_stockfish_android.sh <lichess-mobile-dir> [arm64-v8a|x86_64|all]
#
# - arm64-v8a: Downloads official release tarball, verifies pinned SHA-256, safely extracts binary.
# - x86_64:    Clones official Stockfish tag sf_19 and cross-compiles with Android NDK.

if [[ $# -lt 1 || $# -gt 2 ]]; then
  echo "Usage: $0 <lichess-mobile-dir> [arm64-v8a|x86_64|all]" >&2
  exit 1
fi

TARGET_DIR="$1"
ABI_FILTER="${2:-arm64-v8a}"

SF19_TAG="sf_19"
SF19_ARM64_URL="https://github.com/official-stockfish/Stockfish/releases/download/${SF19_TAG}/stockfish-android-arm64-universal.tar.gz"
SF19_ARM64_SHA256="ebb24051aa4a222b4daaf049b882ecf1163d370c128fe02316602643f4d5e426"
SF19_REPO_URL="https://github.com/official-stockfish/Stockfish.git"

WORK_DIR="$(mktemp -d)"
trap 'rm -rf "${WORK_DIR}"' EXIT

install_arm64() {
  local out_dir="${TARGET_DIR}/android/app/src/main/jniLibs/arm64-v8a"
  local archive="${WORK_DIR}/stockfish-android-arm64-universal.tar.gz"
  local extract_dir="${WORK_DIR}/arm64-extract"
  mkdir -p "${out_dir}" "${extract_dir}"

  echo "Downloading Stockfish 19 (${SF19_TAG}) arm64-v8a..."
  curl -fSL --retry 3 --retry-delay 2 -o "${archive}" "${SF19_ARM64_URL}"

  echo "${SF19_ARM64_SHA256}  ${archive}" | sha256sum -c -

  # Reject any archive member with absolute paths or '..' traversal before extracting.
  while IFS= read -r member; do
    if [[ -z "${member}" ]]; then
      continue
    fi
    if [[ "${member}" == /* || "${member}" == \\* || "${member}" == *".."* ]]; then
      echo "ERROR: Unsafe archive path detected in tarball: ${member}" >&2
      exit 1
    fi
  done < <(tar -tzf "${archive}")

  tar -xzf "${archive}" -C "${extract_dir}" --no-same-owner

  local bin
  bin="$(find "${extract_dir}" -type f \( -name 'stockfish*' -o -name 'libstockfish*' \) \
    ! -name '*.txt' ! -name '*.md' ! -name '*.sha256' ! -name '*.json' \
    -printf '%s %p\n' | sort -nr | head -n 1 | cut -d' ' -f2-)"

  if [[ -z "${bin}" || ! -s "${bin}" ]]; then
    echo "ERROR: Could not locate Stockfish 19 binary inside extracted archive." >&2
    exit 1
  fi

  install -m 0755 "${bin}" "${out_dir}/libstockfish19.so"
  ls -lh "${out_dir}/libstockfish19.so"
  echo "OK: Installed ${out_dir}/libstockfish19.so"
}

install_x86_64() {
  local ndk_home="${NDK_HOME:-${ANDROID_NDK_HOME:-}}"
  if [[ -z "${ndk_home}" ]]; then
    echo "ERROR: Set NDK_HOME or ANDROID_NDK_HOME to your Android NDK directory." >&2
    exit 1
  fi

  local cxx="${ndk_home}/toolchains/llvm/prebuilt/linux-x86_64/bin/x86_64-linux-android24-clang++"
  if [[ ! -x "${cxx}" ]]; then
    echo "ERROR: NDK compiler not found: ${cxx}" >&2
    exit 1
  fi

  local src_dir="${WORK_DIR}/stockfish-src"
  local out_dir="${TARGET_DIR}/android/app/src/main/jniLibs/x86_64"
  mkdir -p "${out_dir}"

  echo "Cloning Stockfish ${SF19_TAG} for x86_64 cross-compile..."
  git clone --depth 1 --branch "${SF19_TAG}" "${SF19_REPO_URL}" "${src_dir}"

  local jobs
  jobs="$(nproc 2>/dev/null || echo 4)"

  echo "Building Stockfish 19 (${SF19_TAG}) for x86_64 with NDK..."
  if ! make -C "${src_dir}/src" -j"${jobs}" build ARCH=x86-64 COMP=ndk CXX="${cxx}" STRIP=llvm-strip; then
    echo "WARN: ARCH=x86-64 COMP=ndk failed; retrying with portable ARCH=x86-64-modern..." >&2
    make -C "${src_dir}/src" clean
    make -C "${src_dir}/src" -j"${jobs}" build ARCH=x86-64-modern COMP=clang CXX="${cxx}" LDFLAGS="-static-libstdc++"
  fi

  if [[ ! -s "${src_dir}/src/stockfish" ]]; then
    echo "ERROR: Stockfish x86_64 binary was not produced." >&2
    exit 1
  fi

  install -m 0755 "${src_dir}/src/stockfish" "${out_dir}/libstockfish19.so"
  ls -lh "${out_dir}/libstockfish19.so"
  echo "OK: Installed ${out_dir}/libstockfish19.so"
}

case "${ABI_FILTER}" in
  arm64-v8a)
    install_arm64
    ;;
  x86_64)
    install_x86_64
    ;;
  all)
    install_arm64
    install_x86_64
    ;;
  *)
    echo "ERROR: Unknown ABI '${ABI_FILTER}'. Expected arm64-v8a, x86_64, or all." >&2
    exit 1
    ;;
esac
