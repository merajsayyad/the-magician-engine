#!/usr/bin/env python3
"""Idempotently wires The Magician v1.5.0 & Engine Selector UI into lichess-org/mobile.

Pinned upstream target: b10b320039d4501f7c63e20ce411860b96c3fa0a
Core C++20 engine files remain strictly read-only.
"""

from pathlib import Path
import sys


def replace_once(path: Path, old: str, new: str, marker: str) -> None:
    if not path.is_file():
        print(f"SKIP (missing): {path}")
        return
    src = path.read_text(encoding="utf-8")
    if marker in src:
        print(f"OK (already patched): {path.name}")
        return
    if old not in src:
        print(f"ERROR: Anchor not found in {path}: {old[:60]!r}", file=sys.stderr)
        sys.exit(1)
    path.write_text(src.replace(old, new, 1), encoding="utf-8")
    print(f"OK (patched): {path.name}")


def add_import(path: Path, import_line: str) -> None:
    if not path.is_file():
        return
    src = path.read_text(encoding="utf-8")
    if import_line in src:
        return
    lines = src.splitlines(keepends=True)
    insert_at = 0
    for i, line in enumerate(lines):
        if line.startswith("import "):
            insert_at = i + 1
    lines.insert(insert_at, import_line + "\n")
    path.write_text("".join(lines), encoding="utf-8")


def main() -> None:
    if len(sys.argv) != 2:
        print("Usage: patch_upstream.py <lichess-mobile-dir>", file=sys.stderr)
        sys.exit(1)

    root = Path(sys.argv[1])

    # 1. engine_slot.dart: add `magician` native slot.
    replace_once(
        root / "lib/src/model/engine/engine_slot.dart",
        "  /// An engine reached over HTTP through the Lichess engine broker.",
        "  /// The Magician v1.6.0 or a downloaded official local UCI engine.\n"
        "  magician,\n\n"
        "  /// An engine reached over HTTP through the Lichess engine broker.",
        "  magician,",
    )

    # 2. engine_spec.dart: add MagicianSpec.
    magician_spec_code = """
/// The Magician v1.5.0 (bundled `libmagician.so`) or a downloaded official local UCI binary.
@immutable
final class MagicianSpec extends EngineSpec {
  const MagicianSpec({
    this.engineId = 'the-magician-v1.6.0',
    this.engineName = 'The Magician 1.6.0',
    this.binaryPath,
    this.hashMb = 16,
  });

  final String engineId;
  final String engineName;
  final String? binaryPath;
  final int hashMb;

  @override
  EngineSlot get slot => EngineSlot.magician;

  @override
  String get label => engineName;

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is MagicianSpec &&
          other.engineId == engineId &&
          other.binaryPath == binaryPath &&
          other.hashMb == hashMb;

  @override
  int get hashCode => Object.hash(engineId, binaryPath, hashMb);

  @override
  String toString() => 'MagicianSpec($engineId, hash=${hashMb}MB)';
}
"""
    spec_path = root / "lib/src/model/engine/engine_spec.dart"
    if spec_path.is_file():
        src = spec_path.read_text(encoding="utf-8")
        if "final class MagicianSpec" not in src:
            spec_path.write_text(src + "\n" + magician_spec_code, encoding="utf-8")
            print("OK (patched): engine_spec.dart")
        else:
            print("OK (already patched): engine_spec.dart")

    # 3. engine_factory.dart: route MagicianSpec -> MagicianEngineTransport.connect.
    factory_path = root / "lib/src/model/engine/engine_factory.dart"
    add_import(factory_path, "import 'package:lichess_mobile/src/model/engine/magician_transport.dart';")
    replace_once(
        factory_path,
        "  final Lc0Spec lc0 => Lc0Transport.connect(lc0),",
        "  final Lc0Spec lc0 => Lc0Transport.connect(lc0),\n"
        "  final MagicianSpec magician => MagicianEngineTransport.connect(magician),",
        "final MagicianSpec magician =>",
    )

    # 4. engine_utils.dart: show Magician name & short label in bottom bar chip/popup.
    utils_path = root / "lib/src/model/engine/engine_utils.dart"
    replace_once(
        utils_path,
        "  if (spec is ExternalEngineSpec) return spec.engine.shortName;",
        "  if (spec is ExternalEngineSpec) return spec.engine.shortName;\n"
        "  if (spec is MagicianSpec) {\n"
        "    if (spec.engineId == 'the-magician-v1.6.0') return 'Mag 1.6';\n"
        "    return spec.engineName;\n"
        "  }",
        "if (spec is MagicianSpec)",
    )
    replace_once(
        utils_path,
        "  final name = engineName ?? 'Stockfish';",
        "  if (spec is MagicianSpec) return spec.engineName;\n"
        "  final name = engineName ?? 'Stockfish';",
        "if (spec is MagicianSpec) return spec.engineName;",
    )

    # 5. position_evaluator.dart: route default Game Analysis through magicianSelectionProvider.
    eval_path = root / "lib/src/model/engine/position_evaluator.dart"
    add_import(eval_path, "import 'package:lichess_mobile/src/model/engine/magician_selection_provider.dart';")
    add_import(eval_path, "import 'package:lichess_mobile/src/model/engine/official_engine_catalog.dart';")
    replace_once(
        eval_path,
        "    switch (choice.flavor) {",
        "    if (choice.flavor != StockfishFlavor.variant) {\n"
        "      final mag = ref.read(magicianSelectionProvider);\n"
        "      if (mag.activeEngine.id == kMagicianDefaultEngine.id) {\n"
        "        return MagicianSpec(\n"
        "          engineId: kMagicianDefaultEngine.id,\n"
        "          engineName: 'The Magician 1.6.0',\n"
        "          hashMb: mag.clampedHashMb,\n"
        "        );\n"
        "      }\n"
        "      if (mag.activeEngine.id == kBuiltinLc0Engine.id) {\n"
        "        return const Lc0Spec();\n"
        "      }\n"
        "      if (mag.activeEngine.id == kBuiltinStockfishLightEngine.id) {\n"
        "        return const StockfishSpec.light();\n"
        "      }\n"
        "      if (mag.activeBinaryPath case final binPath?) {\n"
        "        return MagicianSpec(\n"
        "          engineId: mag.activeEngine.id,\n"
        "          engineName: mag.activeEngine.name,\n"
        "          binaryPath: binPath,\n"
        "          hashMb: mag.clampedHashMb,\n"
        "        );\n"
        "      }\n"
        "    }\n\n"
        "    switch (choice.flavor) {",
        "ref.read(magicianSelectionProvider)",
    )

    # 6. engine_settings_widget.dart: add Analysis Engine selector tile in Game Analysis Settings.
    settings_path = root / "lib/src/view/analysis/engine_settings_widget.dart"
    add_import(settings_path, "import 'package:lichess_mobile/src/model/engine/magician_selection_provider.dart';")
    replace_once(
        settings_path,
        "    final chosen = engines.firstWhereOrNull((engine) => engine.id == prefs.externalEngineId);",
        "    final chosen = engines.firstWhereOrNull((engine) => engine.id == prefs.externalEngineId);\n"
        "    final magSelection = ref.watch(magicianSelectionProvider);",
        "final magSelection = ref.watch(magicianSelectionProvider);",
    )
    replace_once(
        settings_path,
        "        ListSection(\n          header: SettingsSectionTitle(context.l10n.engineSettings),\n          children: [",
        "        ListSection(\n"
        "          header: SettingsSectionTitle(context.l10n.engineSettings),\n"
        "          children: [\n"
        "            ListTile(\n"
        "              leading: const Icon(Icons.memory),\n"
        "              title: const Text('Analysis Engine'),\n"
        "              subtitle: Text(\n"
        "                '${magSelection.activeEngine.name} · Hash ${magSelection.clampedHashMb} MB',\n"
        "              ),\n"
        "              trailing: const Icon(Icons.chevron_right),\n"
        "              onTap: () => showMagicianEngineSelectorSheet(context, ref),\n"
        "            ),",
        "showMagicianEngineSelectorSheet(context, ref)",
    )

    # 7. engine_button.dart: add direct Switch Engine button in Game Analysis engine popover.
    btn_path = root / "lib/src/view/engine/engine_button.dart"
    add_import(btn_path, "import 'package:lichess_mobile/src/model/engine/magician_selection_provider.dart';")
    replace_once(
        btn_path,
        "      trailing: canGoDeeper\n"
        "          ? IconButton(\n"
        "              icon: const Icon(Icons.add_circle_outlined),\n"
        "              onPressed: goDeeper,\n"
        "              tooltip: context.l10n.goDeeper,\n"
        "            )\n"
        "          : null,",
        "      trailing: Row(\n"
        "        mainAxisSize: MainAxisSize.min,\n"
        "        children: [\n"
        "          IconButton(\n"
        "            icon: const Icon(Icons.swap_horiz),\n"
        "            tooltip: 'Switch Analysis Engine',\n"
        "            onPressed: () {\n"
        "              Navigator.of(context).pop();\n"
        "              showMagicianEngineSelectorSheet(context, ref);\n"
        "            },\n"
        "          ),\n"
        "          if (canGoDeeper)\n"
        "            IconButton(\n"
        "              icon: const Icon(Icons.add_circle_outlined),\n"
        "              onPressed: goDeeper,\n"
        "              tooltip: context.l10n.goDeeper,\n"
        "            ),\n"
        "        ],\n"
        "      ),",
        "showMagicianEngineSelectorSheet(context, ref)",
    )


    # 8. engine_lines.dart: add compact +/- MultiPV controls above candidate lines.
    lines_path = root / "lib/src/view/engine/engine_lines.dart"
    replace_once(
        lines_path,
        "    return Column(\n"
        "      mainAxisSize: MainAxisSize.min,\n"
        "      crossAxisAlignment: CrossAxisAlignment.start,\n"
        "      mainAxisAlignment: MainAxisAlignment.start,\n"
        "      children: content,\n"
        "    );",
        "    return Column(\n"
        "      mainAxisSize: MainAxisSize.min,\n"
        "      crossAxisAlignment: CrossAxisAlignment.start,\n"
        "      mainAxisAlignment: MainAxisAlignment.start,\n"
        "      children: [\n"
        "        Row(\n"
        "          mainAxisAlignment: MainAxisAlignment.end,\n"
        "          children: [\n"
        "            Text(\n"
        "              'PV $numEvalLines',\n"
        "              style: TextStyle(\n"
        "                fontSize: 11,\n"
        "                fontWeight: FontWeight.w600,\n"
        "                color: textShade(context, 0.7),\n"
        "              ),\n"
        "            ),\n"
        "            IconButton(\n"
        "              icon: const Icon(Icons.remove_circle_outline, size: 18),\n"
        "              tooltip: 'Decrease MultiPV lines',\n"
        "              visualDensity: VisualDensity.compact,\n"
        "              padding: EdgeInsets.zero,\n"
        "              constraints: const BoxConstraints(minWidth: 32, minHeight: 28),\n"
        "              onPressed: numEvalLines > 1\n"
        "                  ? () => ref\n"
        "                      .read(engineEvaluationPreferencesProvider.notifier)\n"
        "                      .setNumEvalLines(numEvalLines - 1)\n"
        "                  : null,\n"
        "            ),\n"
        "            IconButton(\n"
        "              icon: const Icon(Icons.add_circle_outline, size: 18),\n"
        "              tooltip: 'Increase MultiPV lines',\n"
        "              visualDensity: VisualDensity.compact,\n"
        "              padding: EdgeInsets.zero,\n"
        "              constraints: const BoxConstraints(minWidth: 32, minHeight: 28),\n"
        "              onPressed: numEvalLines < 3\n"
        "                  ? () => ref\n"
        "                      .read(engineEvaluationPreferencesProvider.notifier)\n"
        "                      .setNumEvalLines(numEvalLines + 1)\n"
        "                  : null,\n"
        "            ),\n"
        "          ],\n"
        "        ),\n"
        "        ...content,\n"
        "      ],\n"
        "    );",
        "Decrease MultiPV lines",
    )


if __name__ == "__main__":
    main()
