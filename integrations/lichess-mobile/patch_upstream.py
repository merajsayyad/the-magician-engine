#!/usr/bin/env python3
"""Idempotently wires The Magician v2.0.1 & Dual-Engine Eval Bar into lichess-org/mobile.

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
        "  /// The Magician v2.0.1 or a downloaded official local UCI engine.\n"
        "  magician,\n\n"
        "  /// An engine reached over HTTP through the Lichess engine broker.",
        "  magician,",
    )

    # 2. engine_spec.dart: add MagicianSpec.
    magician_spec_code = """
/// The Magician v2.0.1 (bundled `libmagician.so`) or a downloaded official local UCI binary.
@immutable
final class MagicianSpec extends EngineSpec {
  const MagicianSpec({
    this.engineId = 'the-magician-v2.0.1',
    this.engineName = 'The Magician 2.0.1',
    this.binaryPath,
    this.hashMb = 16,
    this.multiPv = 1,
    this.chaos = 25,
  });

  final String engineId;
  final String engineName;
  final String? binaryPath;
  final int hashMb;
  final int multiPv;
  final int chaos;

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
          other.hashMb == hashMb &&
          other.multiPv == multiPv &&
          other.chaos == chaos;

  @override
  int get hashCode => Object.hash(engineId, binaryPath, hashMb, multiPv, chaos);

  @override
  String toString() => 'MagicianSpec($engineId, hash=${hashMb}MB, mpv=$multiPv, chaos=$chaos)';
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
        "    if (spec.engineId == 'the-magician-v2.0.1' || spec.engineId == 'the-magician-v2.0.0') return 'Mag 2.0.1';\n"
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
        "          engineName: 'The Magician 2.0.1',\n"
        "          hashMb: mag.clampedHashMb,\n"
        "          multiPv: ref.read(engineEvaluationPreferencesProvider).numEvalLines,\n"
        "          chaos: mag.clampedChaos,\n"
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
        "          multiPv: ref.read(engineEvaluationPreferencesProvider).numEvalLines,\n"
        "        );\n"
        "      }\n"
        "    }\n\n"
        "    switch (choice.flavor) {",
        "ref.read(magicianSelectionProvider)",
    )
    # 5b. position_evaluator.dart: honor manual Target Depth for The Magician instead of
    # silently capping at depth 7-10 via stray movetime limits.
    replace_once(
        eval_path,
        "      limit: SearchLimit.movetime(work.searchTime),",
        "      limit: ref.read(magicianSelectionProvider).activeEngine.id == kMagicianDefaultEngine.id\n"
        "          ? SearchLimit.depth(ref.read(magicianSelectionProvider).clampedDepth)\n"
        "          : SearchLimit.movetime(work.searchTime),",
        "SearchLimit.depth(ref.read(magicianSelectionProvider).clampedDepth)",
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
        "                '${magSelection.activeEngine.name} · D${magSelection.clampedDepth} · Hash ${magSelection.clampedHashMb} MB · Chaos ${magSelection.clampedChaos}%',\n"
        "              ),\n"
        "              trailing: const Icon(Icons.chevron_right),\n"
        "              onTap: () => showMagicianEngineSelectorSheet(context, ref),\n"
        "            ),\n"
        "            SliderSettingsTile(\n"
        "              title: const Text('Target Depth (Default 16)'),\n"
        "              explanation: 'Preferred analysis depth (guarded by stop/movetime).',\n"
        "              value: magSelection.clampedDepth.toDouble(),\n"
        "              values: const [6, 8, 10, 12, 14, 16, 18, 20, 22, 24],\n"
        "              labelBuilder: (value) => 'D${value.toInt()}',\n"
        "              onChangeEnd: (value) => ref\n"
        "                  .read(magicianSelectionProvider.notifier)\n"
        "                  .setTargetDepth(value.toInt()),\n"
        "            ),\n"
        "            SliderSettingsTile(\n"
        "              title: const Text('Chaos / Alien Bias'),\n"
        "              explanation: 'Scales king-hunt & sacrificial initiative (0 = classic, 100 = max).',\n"
        "              value: magSelection.clampedChaos.toDouble(),\n"
        "              values: const [0, 10, 25, 40, 60, 80, 100],\n"
        "              labelBuilder: (value) => '${value.toInt()}%',\n"
        "              onChangeEnd: (value) => ref\n"
        "                  .read(magicianSelectionProvider.notifier)\n"
        "                  .setChaos(value.toInt()),\n"
        "            ),\n"
        "            SwitchSettingTile(\n"
        "              title: const Text('Dual-Engine Eval Bar (Stockfish)'),\n"
        "              subtitle: Text(\n"
        "                'Magician drives PV lines; Stockfish drives Eval Bar only (1 thread, ${magSelection.clampedEvalBarHashMb} MB, ${magSelection.clampedEvalBarDebounceMs} ms debounce).',\n"
        "              ),\n"
        "              value: magSelection.dualEngineEvalBar,\n"
        "              onChanged: (value) => ref\n"
        "                  .read(magicianSelectionProvider.notifier)\n"
        "                  .setDualEngineEvalBar(value),\n"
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


    # 9b. analysis_board.dart: clear stale castling arrows on castling moves and Board Editor reloads.
    board_path = root / "lib/src/view/analysis/analysis_board.dart"
    replace_once(
        board_path,
        "    if (prevFen != newFen) {\n"
        "      controller.pendingPromotion = null;\n"
        "      controller.updatePosition(gameData, resetPremove: true);\n"
        "      final explosionSquares = next.explosionSquares;\n"
        "      if (explosionSquares != null) {\n"
        "        controller.triggerExplosion(explosionSquares.toSet());\n"
        "      }\n"
        "    } else {\n"
        "      controller.updatePosition(gameData);\n"
        "    }",
        "    final isCastlingTransition = next.currentNode.sanMove?.isCastles == true;\n"
        "    final isReloadOrChange = prevFen != newFen || prev?.lastMove != next.lastMove || isCastlingTransition;\n"
        "    if (isReloadOrChange) {\n"
        "      controller.pendingPromotion = null;\n"
        "      controller.updatePosition(gameData, resetPremove: true);\n"
        "      final explosionSquares = next.explosionSquares;\n"
        "      if (explosionSquares != null) {\n"
        "        controller.triggerExplosion(explosionSquares.toSet());\n"
        "      }\n"
        "    } else {\n"
        "      controller.updatePosition(gameData);\n"
        "    }",
        "final isCastlingTransition =",
    )
    replace_once(
        board_path,
        "    if (eval.position.fen != currentPosition.fen) {",
        "    if (eval.position.fen != currentPosition.fen || (analysisState.currentNode.sanMove?.isCastles == true && localEval?.position.fen != currentPosition.fen)) {",
        "analysisState.currentNode.sanMove?.isCastles == true && localEval?.position.fen != currentPosition.fen",
    )

    # 9. analysis_board.dart: render #1, #2, #3... rank badges directly on MultiPV arrow targets.
    replace_once(
        board_path,
        "    return BoardWidget(\n"
        "      size: widget.boardSize,\n"
        "      orientation: analysisState.pov,\n"
        "      controller: ctrl,\n"
        "      onMove: (move, {viaDragAndDrop}) => onUserMove(move),\n"
        "      shapes: externalShapes,\n"
        "      settings: boardPrefs\n"
        "          .toBoardSettings(analysisState.variant, appBrightness: Theme.of(context).brightness)\n"
        "          .copyWith(\n"
        "            borderRadius: widget.boardRadius,\n"
        "            boxShadow: widget.boardRadius != null ? boardShadows : const <BoxShadow>[],\n"
        "            drawShape: DrawShapeOptions(\n"
        "              enable: boardPrefs.enableShapeDrawings,\n"
        "              newShapeColor: boardPrefs.shapeColor.color,\n"
        "            ),\n"
        "          ),\n"
        "      annotations: boardAnnotations,\n"
        "    );",
        "    final board = BoardWidget(\n"
        "      size: widget.boardSize,\n"
        "      orientation: analysisState.pov,\n"
        "      controller: ctrl,\n"
        "      onMove: (move, {viaDragAndDrop}) => onUserMove(move),\n"
        "      shapes: externalShapes,\n"
        "      settings: boardPrefs\n"
        "          .toBoardSettings(analysisState.variant, appBrightness: Theme.of(context).brightness)\n"
        "          .copyWith(\n"
        "            borderRadius: widget.boardRadius,\n"
        "            boxShadow: widget.boardRadius != null ? boardShadows : const <BoxShadow>[],\n"
        "            drawShape: DrawShapeOptions(\n"
        "              enable: boardPrefs.enableShapeDrawings,\n"
        "              newShapeColor: boardPrefs.shapeColor.color,\n"
        "            ),\n"
        "          ),\n"
        "      annotations: boardAnnotations,\n"
        "    );\n"
        "    final enginePrefs = ref.watch(engineEvaluationPreferencesProvider);\n"
        "    final localEval = ref.watch(\n"
        "      engineEvaluationProvider(engineEvaluationFilters).select((v) => v.eval),\n"
        "    );\n"
        "    final rankedEval = pickBestClientEval(\n"
        "      localEval: localEval,\n"
        "      savedEval: currentNode.eval,\n"
        "    );\n"
        "    final showRanks = !hideBestMoveArrow &&\n"
        "        analysisState.isEngineAvailable(enginePrefs) &&\n"
        "        analysisPrefs.showBestMoveArrow &&\n"
        "        position != null &&\n"
        "        rankedEval != null &&\n"
        "        rankedEval.position.fen == position.fen;\n"
        "    if (!showRanks) return board;\n"
        "    final sqSize = widget.boardSize / 8.0;\n"
        "    const rankColors = <Color>[\n"
        "      Color(0xE6003088),\n"
        "      Color(0xE60F766E),\n"
        "      Color(0xE6B45309),\n"
        "    ];\n"
        "    final badges = <Widget>[];\n"
        "    final maxLines = math.max(1, enginePrefs.numEvalLines);\n"
        "    final seenTargets = <Square>{};\n"
        "    for (final (idx, bm) in rankedEval.bestMoves.take(maxLines).indexed) {\n"
        "      final move = bm.move;\n"
        "      if (!seenTargets.add(move.to)) continue;\n"
        "      final file = move.to.file.value;\n"
        "      final rank = move.to.rank.value;\n"
        "      final col = analysisState.pov == Side.white ? file : 7 - file;\n"
        "      final row = analysisState.pov == Side.white ? 7 - rank : rank;\n"
        "      badges.add(\n"
        "        Positioned(\n"
        "          left: col * sqSize + 2,\n"
        "          top: row * sqSize + 2,\n"
        "          child: IgnorePointer(\n"
        "            child: Container(\n"
        "              padding: const EdgeInsets.symmetric(horizontal: 4, vertical: 1),\n"
        "              decoration: BoxDecoration(\n"
        "                color: rankColors[idx < rankColors.length ? idx : rankColors.length - 1],\n"
        "                borderRadius: BorderRadius.circular(8),\n"
        "                border: Border.all(color: Colors.white, width: 1),\n"
        "              ),\n"
        "              child: Text(\n"
        "                '#${idx + 1}',\n"
        "                style: const TextStyle(\n"
        "                  color: Colors.white,\n"
        "                  fontSize: 9,\n"
        "                  fontWeight: FontWeight.w800,\n"
        "                  height: 1.1,\n"
        "                ),\n"
        "              ),\n"
        "            ),\n"
        "          ),\n"
        "        ),\n"
        "      );\n"
        "    }\n"
        "    return Stack(children: [board, ...badges]);",
        "#${idx + 1}",
    )

    # 10. engine_gauge.dart: consume optional Dual-Engine Stockfish Eval Bar sidecar
    #     while keeping The Magician strictly for primary analysis / MultiPV lines.
    gauge_path = root / "lib/src/view/engine/engine_gauge.dart"
    add_import(gauge_path, "import 'package:lichess_mobile/src/model/engine/magician_eval_bar_provider.dart';")
    replace_once(
        gauge_path,
        "    final localEval = params.isLocalEngineAvailable\n"
        "        ? ref.watch(engineEvaluationProvider(params.filters)).eval\n"
        "        : null;\n"
        "    final eval = pickBestEval(\n"
        "      localEval: localEval,\n"
        "      savedEval: params.savedEval,\n"
        "      serverEval: params.serverEval,\n"
        "    );",
        "    final localEval = params.isLocalEngineAvailable\n"
        "        ? ref.watch(engineEvaluationProvider(params.filters)).eval\n"
        "        : null;\n"
        "    final sidecarEnabled = ref.watch(\n"
        "      evalBarSidecarConfigProvider.select((c) => c.enabled),\n"
        "    );\n"
        "    final sidecarEval = params.isLocalEngineAvailable && sidecarEnabled\n"
        "        ? ref.watch(evalBarSidecarEvalProvider(params.position))\n"
        "        : null;\n"
        "    final eval = pickBestEval(\n"
        "      localEval: sidecarEval ?? localEval,\n"
        "      savedEval: params.savedEval,\n"
        "      serverEval: params.serverEval,\n"
        "    );",
        "evalBarSidecarEvalProvider(params.position)",
    )


if __name__ == "__main__":
    main()
