# The Magician `v1.5.0` × Lichess Mobile Integration Overlay

> **Upstream Base:** `https://github.com/lichess-org/mobile` (pinned commit: `b10b320039d4501f7c63e20ce411860b96c3fa0a`)  
> **Overlay & Combined APK License:** **GPLv3** (see [`LICENSE`](LICENSE))  
> **Core Engine License:** **MIT** (`the-magician-engine` `v1.5.0` remains strictly read-only & separate)

## What This Overlay Adds
1. **The Magician Engine `v1.5.0` (Pinned Default, Offline, Zero NNUE):**
   - Cross-compiled unmodified from `main.cpp` + `src/*.hpp` via Android NDK (`arm64-v8a`, `-static-libstdc++ -fPIE -pie`) into `jniLibs/arm64-v8a/libmagician.so`.
   - Executed over `stdin`/`stdout` UCI via `MagicianUciChannel.kt` (`MethodChannel`: `org.lichess.mobile/magician_uci`).
   - `Hash` strictly clamped **`1–32 MB` (default `16 MB`)**.
2. **Engine Selector Sheet (`magician_engine_selector.dart`):**
   - Material 3 touch-first sheet (`>= 48×48dp` targets, dark/light theme parity).
   - **The Magician `v1.5.0`** pinned first & selected by default, with live status pill (`Active` / `Searching` / `Ready` / `Stopped`) and `1–32 MB` Hash slider.
   - Single-tap switching between Magician and verified downloaded official UCI engines.
3. **One-Click Official Engine Downloader (`official_engine_catalog.dart`):**
   - Strict HTTPS allowlist: **official public GitHub releases only** (`https://github.com/<org>/<repo>/releases/download/...`).
   - Live progress bar, `Cancel` cleanup, SHA-256 checksum verification before promoting, and **automatic fallback to `The Magician v1.5.0`** on any error/mismatch/handshake failure.

## Quick Apply (Local or CI)
```bash
# 1. Cross-compile unmodified Magician v1.5.0 engine (arm64-v8a)
bash integrations/lichess-mobile/native/build_magician_android.sh \
  /path/to/lichess-mobile

# 2. Apply Kotlin + Dart overlay & patch extractNativeLibs="true"
bash integrations/lichess-mobile/apply_overlay.sh \
  /path/to/lichess-mobile
```

## Minimal Upstream Hook Points
When wiring directly into Lichess Mobile's Dart 3.x / Freezed engine layer:
- `android/app/src/main/kotlin/.../MainActivity.kt` — register `MagicianUciChannel(this, flutterEngine.dartExecutor.binaryMessenger)` in `configureFlutterEngine`.
- `lib/src/model/engine/engine_slot.dart` — add `magician` slot (`isNative => true`).
- `lib/src/model/engine/engine_spec.dart` — add `MagicianSpec` pointing at `EngineSlot.magician`.
- `lib/src/model/engine/engine_factory.dart` — route `MagicianSpec` to `MagicianTransport.connect(...)`.
- `lib/src/view/engine/` — expose `MagicianEngineSelectorSheet` from the Analysis engine menu.

## Zero-Secret & Clean-Room Guarantee
- Zero PATs, API keys, or tokens anywhere in this overlay or CI workflow.
- Zero proprietary/closed-source code or assets (compiled `.apks` files are never extracted or modified).

## ABI & Install Compatibility Notes (Release Notes)
- **`arm64-v8a` (`lichess-magician-arm64-debug-apk`):** Primary blocking build for Android phones/tablets and ARM-based Chromebooks.
- **`x86_64` (`lichess-magician-x86_64-debug-apk`):** Non-blocking CI test build (`continue-on-error: true`) for Intel/AMD Chromebooks (ARCVM/Android container) and `x86_64` emulators.
- **Universal ABI option (`build_magician_android.sh <dir> all`):** Compiles both `arm64-v8a` and `x86_64` binaries into `jniLibs/`. Separate per-ABI APKs are preferred over a universal APK for smaller downloads, and `MagicianUciChannel.kt` resolves `libmagician.so` per ABI via `context.applicationInfo.nativeLibraryDir`.
- **Signature / uninstall caveats:** CI debug APKs are signed with ephemeral runner debug keys. Installing an APK from a different CI run—or switching between debug and future release-signed APKs—fails with `INSTALL_FAILED_UPDATE_INCOMPATIBLE`; uninstall the existing app first (note: this clears local app data/settings).
- **License boundary reminder:** The combined APK and overlay are **GPLv3**; the core C++20 engine remains **MIT**, offline, zero ML/NNUE, with `Hash` clamped **`1–32 MB` (default `16 MB`)**.
