#!/usr/bin/env bash
set -euo pipefail

# Idempotently applies the Stockfish 19 + The Magician v2.0.1 GPLv3 integration overlay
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
   "${OVERLAY_DIR}/lib/src/model/engine/magician_selection_provider.dart" \
   "${OVERLAY_DIR}/lib/src/model/engine/magician_eval_bar_provider.dart" \
   "${OVERLAY_DIR}/lib/src/model/engine/magician_pv_harness.dart" \
   "${TARGET_DIR}/lib/src/model/engine/"
cp "${OVERLAY_DIR}/lib/src/view/engine/magician_engine_selector.dart" \
   "${OVERLAY_DIR}/lib/src/view/engine/magician_mode_bar.dart" \
   "${TARGET_DIR}/lib/src/view/engine/"

# 2b. Wire Stockfish 19 + Magician Mode PV Harness UI into upstream Lichess Mobile screens.
python3 "${OVERLAY_DIR}/patch_upstream.py" "${TARGET_DIR}"

# 3. Copy full GPLv3 text, overlay boundary notice, and root MIT engine license.
REPO_ROOT="$(cd "${OVERLAY_DIR}/../.." && pwd)"
mkdir -p "${TARGET_DIR}/third_party/the-magician-engine"
cp "${OVERLAY_DIR}/LICENSE" "${TARGET_DIR}/third_party/the-magician-engine/OVERLAY_NOTICE.txt"
if [[ -f "${OVERLAY_DIR}/GPL-3.0.txt" ]]; then
  cp "${OVERLAY_DIR}/GPL-3.0.txt" "${TARGET_DIR}/third_party/the-magician-engine/OVERLAY_GPLV3.txt"
else
  echo "WARNING: Full GPLv3 text not found at ${OVERLAY_DIR}/GPL-3.0.txt" >&2
fi
if [[ -f "${REPO_ROOT}/LICENSE" ]]; then
  cp "${REPO_ROOT}/LICENSE" "${TARGET_DIR}/third_party/the-magician-engine/ENGINE_MIT_LICENSE.txt"
else
  echo "WARNING: Root MIT LICENSE not found at ${REPO_ROOT}/LICENSE" >&2
fi

# 4. Enable legacy jniLibs packaging in Gradle (modern AGP equivalent of extractNativeLibs="true").
#    Do NOT set android:extractNativeLibs in AndroidManifest.xml because AGP rejects it in packageDebug.
#    Also rename the installed Android application label to "Magician Chess".
MANIFEST="${TARGET_DIR}/android/app/src/main/AndroidManifest.xml"
if [[ -f "$MANIFEST" ]]; then
  if grep -q 'extractNativeLibs=' "$MANIFEST"; then
    sed -i -E 's/[[:space:]]*android:extractNativeLibs="[^"]*"//g' "$MANIFEST"
  fi
  if grep -q 'android:label=' "$MANIFEST"; then
    sed -i -E 's/android:label="[^"]*"/android:label="Magician Chess"/' "$MANIFEST"
  fi
fi

GRADLE_KTS="${TARGET_DIR}/android/app/build.gradle.kts"
GRADLE_GROOVY="${TARGET_DIR}/android/app/build.gradle"
if [[ -f "$GRADLE_KTS" ]]; then
  if ! grep -q 'useLegacyPackaging' "$GRADLE_KTS"; then
    python3 - "$GRADLE_KTS" <<'PYEOF'
import sys
path = sys.argv[1]
with open(path, 'r', encoding='utf-8') as f:
    src = f.read()
snippet = "\nandroid {\n    packaging {\n        jniLibs {\n            useLegacyPackaging = true\n        }\n    }\n}\n"
with open(path, 'w', encoding='utf-8') as f:
    f.write(src + snippet)
PYEOF
    echo "OK: Enabled jniLibs.useLegacyPackaging = true in ${GRADLE_KTS}"
  fi
elif [[ -f "$GRADLE_GROOVY" ]]; then
  if ! grep -q 'useLegacyPackaging' "$GRADLE_GROOVY"; then
    python3 - "$GRADLE_GROOVY" <<'PYEOF'
import sys
path = sys.argv[1]
with open(path, 'r', encoding='utf-8') as f:
    src = f.read()
snippet = "\nandroid {\n    packagingOptions {\n        jniLibs {\n            useLegacyPackaging true\n        }\n    }\n}\n"
with open(path, 'w', encoding='utf-8') as f:
    f.write(src + snippet)
PYEOF
    echo "OK: Enabled jniLibs.useLegacyPackaging true in ${GRADLE_GROOVY}"
  fi
fi

# 5. Wire MagicianUciChannel into MainActivity.kt (idempotent) or print exact snippet.
MAIN_ACTIVITY=$(find "${TARGET_DIR}/android/app/src/main/kotlin" -name 'MainActivity.kt' 2>/dev/null | head -n 1 || true)
if [[ -n "$MAIN_ACTIVITY" ]]; then
  if grep -q 'MagicianUciChannel' "$MAIN_ACTIVITY"; then
    echo "OK: MagicianUciChannel already wired in ${MAIN_ACTIVITY}"
  elif grep -q 'super\.configureFlutterEngine(flutterEngine)' "$MAIN_ACTIVITY"; then
    python3 - "$MAIN_ACTIVITY" <<'PYEOF'
import sys
path = sys.argv[1]
with open(path, 'r', encoding='utf-8') as f:
    src = f.read()

import_line = 'import org.lichess.mobile.magician.MagicianUciChannel\n'
if import_line not in src:
    lines = src.splitlines(keepends=True)
    idx = 0
    for i, line in enumerate(lines):
        if line.startswith('package '):
            idx = i + 1
            break
    lines.insert(idx, '\n' + import_line)
    src = ''.join(lines)

hook = 'super.configureFlutterEngine(flutterEngine)'
replacement = (
    'super.configureFlutterEngine(flutterEngine)\n'
    '        MagicianUciChannel(this, flutterEngine.dartExecutor.binaryMessenger)'
)
src = src.replace(hook, replacement, 1)

with open(path, 'w', encoding='utf-8') as f:
    f.write(src)
PYEOF
    echo "OK: Auto-wired MagicianUciChannel in ${MAIN_ACTIVITY}"
  else
    echo "NOTE: Add the following to ${MAIN_ACTIVITY}:"
    echo "  import org.lichess.mobile.magician.MagicianUciChannel"
    echo "  override fun configureFlutterEngine(flutterEngine: FlutterEngine) {"
    echo "      super.configureFlutterEngine(flutterEngine)"
    echo "      MagicianUciChannel(this, flutterEngine.dartExecutor.binaryMessenger)"
    echo "  }"
  fi
else
  echo "NOTE: MainActivity.kt not found; wire MagicianUciChannel(this, flutterEngine.dartExecutor.binaryMessenger) in configureFlutterEngine()."
fi

echo "Applied Stockfish 19 + The Magician v2.0.1 overlay to ${TARGET_DIR}"
