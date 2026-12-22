#!/usr/bin/env bash
set -euo pipefail

# Idempotently applies The Magician v1.5.0 GPLv3 integration overlay
# onto a checkout of https://github.com/lichess-org/mobile.
#
# Usage:
#   ./apply_overlay.sh /path/to/lichess-mobile

if [[ $# -ne 1 ]]; then
  echo "Usage: $0 <lichess-mobile-dir>" >&2
  exit 1
fi

OVERLAY_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TARGET_DIR="$1"

if [[ ! -f "${TARGET_DIR}/pubspec.yaml" ]]; then
  echo "ERROR: ${TARGET_DIR} does not look like a Flutter/lichess-org/mobile checkout." >&2
  exit 1
fi

# 1. Copy Kotlin MethodChannel bridge.
KT_DST="${TARGET_DIR}/android/app/src/main/kotlin/org/lichess/mobile/magician"
mkdir -p "$KT_DST"
cp "${OVERLAY_DIR}/android/MagicianUciChannel.kt" "${KT_DST}/MagicianUciChannel.kt"

# 2. Copy standalone Dart integration modules (zero edits to Freezed files).
mkdir -p "${TARGET_DIR}/lib/src/model/engine"
mkdir -p "${TARGET_DIR}/lib/src/view/engine"
cp "${OVERLAY_DIR}/lib/src/model/engine/magician_transport.dart" \
   "${OVERLAY_DIR}/lib/src/model/engine/official_engine_catalog.dart" \
   "${TARGET_DIR}/lib/src/model/engine/"
cp "${OVERLAY_DIR}/lib/src/view/engine/magician_engine_selector.dart" \
   "${TARGET_DIR}/lib/src/view/engine/"

# 3. Copy MIT attribution notice alongside GPLv3 overlay license.
mkdir -p "${TARGET_DIR}/third_party/the-magician-engine"
cp "${OVERLAY_DIR}/LICENSE" "${TARGET_DIR}/third_party/the-magician-engine/OVERLAY_GPLV3.txt"

# 4. Ensure AndroidManifest extracts native libs so libmagician.so is executable.
MANIFEST="${TARGET_DIR}/android/app/src/main/AndroidManifest.xml"
if [[ -f "$MANIFEST" ]] && ! grep -q 'extractNativeLibs' "$MANIFEST"; then
  sed -i 's/<application$/<application android:extractNativeLibs="true"/' "$MANIFEST"
  sed -i 's/<application /<application android:extractNativeLibs="true" /' "$MANIFEST"
fi

echo "Applied The Magician v1.5.0 overlay to ${TARGET_DIR}"
