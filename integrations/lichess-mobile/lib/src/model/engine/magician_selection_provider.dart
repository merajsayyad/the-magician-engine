import 'dart:io';

import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:lichess_mobile/src/model/engine/magician_transport.dart';
import 'package:lichess_mobile/src/model/engine/official_engine_catalog.dart';
import 'package:lichess_mobile/src/view/engine/magician_engine_selector.dart';
import 'package:material_ui/material_ui.dart';
import 'package:path_provider/path_provider.dart';

/// Immutable state for the active local analysis engine selection.
///
/// Defaults strictly to [kMagicianDefaultEngine] (The Magician v2.0.1,
/// bundled `libmagician.so`, Hash clamped `1–32 MB`, default `16 MB`).
class MagicianSelectionState {
  const MagicianSelectionState({
    this.activeEngine = kMagicianDefaultEngine,
    this.hashMb = MagicianTransport.kMagicianDefaultHashMb,
    this.targetDepth = MagicianTransport.kMagicianDefaultDepth,
    this.chaos = MagicianTransport.kMagicianDefaultChaos,
    this.dualEngineEvalBar = false,
    this.evalBarDebounceMs = 300,
    this.evalBarMaxThreads = 1,
    this.evalBarMaxHashMb = 16,
    this.installedEngines = const <OfficialEngineEntry>[],
    this.installedPaths = const <String, String>{},
  });

  final OfficialEngineEntry activeEngine;
  final int hashMb;
  final int targetDepth;
  final int chaos;

  /// Dual-Engine Analysis Split (v2.0.1):
  /// When true, The Magician remains the primary MultiPV move/arrow engine while
  /// lightweight built-in Stockfish drives ONLY the Evaluation Bar with tight
  /// mobile caps (1 thread, <= 16 MB Hash, debounced requests).
  final bool dualEngineEvalBar;
  final int evalBarDebounceMs;
  final int evalBarMaxThreads;
  final int evalBarMaxHashMb;

  final List<OfficialEngineEntry> installedEngines;
  final Map<String, String> installedPaths;

  /// Binary path for the active downloaded UCI engine, or null for bundled `libmagician.so`.
  String? get activeBinaryPath =>
      activeEngine.isBuiltIn ? null : installedPaths[activeEngine.id];

  int get clampedHashMb => activeEngine.id == kMagicianDefaultEngine.id
      ? MagicianTransport.clampHashMb(hashMb)
      : hashMb.clamp(activeEngine.minHashMb, activeEngine.maxHashMb);

  int get clampedDepth => MagicianTransport.clampDepth(targetDepth);
  int get clampedChaos => MagicianTransport.clampChaos(chaos);
  int get clampedEvalBarHashMb => evalBarMaxHashMb.clamp(1, 16);
  int get clampedEvalBarThreads => evalBarMaxThreads.clamp(1, 2);
  int get clampedEvalBarDebounceMs => evalBarDebounceMs.clamp(150, 1000);

  MagicianSelectionState copyWith({
    OfficialEngineEntry? activeEngine,
    int? hashMb,
    int? targetDepth,
    int? chaos,
    bool? dualEngineEvalBar,
    int? evalBarDebounceMs,
    int? evalBarMaxThreads,
    int? evalBarMaxHashMb,
    List<OfficialEngineEntry>? installedEngines,
    Map<String, String>? installedPaths,
  }) => MagicianSelectionState(
    activeEngine: activeEngine ?? this.activeEngine,
    hashMb: hashMb ?? this.hashMb,
    targetDepth: targetDepth ?? this.targetDepth,
    chaos: chaos ?? this.chaos,
    dualEngineEvalBar: dualEngineEvalBar ?? this.dualEngineEvalBar,
    evalBarDebounceMs: evalBarDebounceMs ?? this.evalBarDebounceMs,
    evalBarMaxThreads: evalBarMaxThreads ?? this.evalBarMaxThreads,
    evalBarMaxHashMb: evalBarMaxHashMb ?? this.evalBarMaxHashMb,
    installedEngines: installedEngines ?? this.installedEngines,
    installedPaths: installedPaths ?? this.installedPaths,
  );
}

class MagicianSelectionController extends Notifier<MagicianSelectionState> {
  @override
  MagicianSelectionState build() => const MagicianSelectionState();

  void selectEngine(OfficialEngineEntry entry) {
    final nextHash = entry.id == kMagicianDefaultEngine.id
        ? MagicianTransport.clampHashMb(entry.defaultHashMb)
        : entry.defaultHashMb.clamp(entry.minHashMb, entry.maxHashMb);
    state = state.copyWith(activeEngine: entry, hashMb: nextHash);
  }

  void setHashMb(int hashMb) {
    final active = state.activeEngine;
    final clamped = active.id == kMagicianDefaultEngine.id
        ? MagicianTransport.clampHashMb(hashMb)
        : hashMb.clamp(active.minHashMb, active.maxHashMb);
    state = state.copyWith(hashMb: clamped);
  }

  void setTargetDepth(int depth) {
    state = state.copyWith(targetDepth: MagicianTransport.clampDepth(depth));
  }

  void setChaos(int chaos) {
    state = state.copyWith(chaos: MagicianTransport.clampChaos(chaos));
  }

  void setDualEngineEvalBar(bool enabled) {
    state = state.copyWith(dualEngineEvalBar: enabled);
  }

  void setEvalBarDebounceMs(int debounceMs) {
    state = state.copyWith(evalBarDebounceMs: debounceMs.clamp(150, 1000));
  }

  void registerDownloadedEngine(
    OfficialEngineEntry entry,
    String path, {
    required bool verified,
  }) {
    final updatedEntry = OfficialEngineEntry(
      id: entry.id,
      name: entry.name,
      version: entry.version,
      isBuiltIn: false,
      subtitle: verified ? '${entry.subtitle} · SHA-256 & UCI OK' : '${entry.subtitle} · UCI OK',
      downloadUrl: entry.downloadUrl,
      expectedSha256: entry.expectedSha256,
      approxSizeMb: entry.approxSizeMb,
      defaultHashMb: entry.defaultHashMb,
      minHashMb: entry.minHashMb,
      maxHashMb: entry.maxHashMb,
    );
    final nextList = [
      ...state.installedEngines.where((e) => e.id != entry.id),
      updatedEntry,
    ];
    final nextPaths = Map<String, String>.from(state.installedPaths)
      ..[entry.id] = path;
    state = state.copyWith(
      activeEngine: updatedEntry,
      hashMb: updatedEntry.defaultHashMb.clamp(
        updatedEntry.minHashMb,
        updatedEntry.maxHashMb,
      ),
      installedEngines: nextList,
      installedPaths: nextPaths,
    );
  }

  void fallbackToMagician() {
    state = state.copyWith(
      activeEngine: kMagicianDefaultEngine,
      hashMb: MagicianTransport.kMagicianDefaultHashMb,
    );
  }
}

final magicianSelectionProvider =
    NotifierProvider<MagicianSelectionController, MagicianSelectionState>(
      MagicianSelectionController.new,
      name: 'MagicianSelectionProvider',
    );

/// Opens [MagicianEngineSelectorSheet] from Game Analysis or Engine Settings.
Future<void> showMagicianEngineSelectorSheet(
  BuildContext context,
  WidgetRef ref, {
  String statusLabel = 'Active',
  VoidCallback? onEngineChanged,
}) async {
  final supportDir = await getApplicationSupportDirectory();
  final downloadDir = Directory('${supportDir.path}/magician_engines');
  if (!context.mounted) return;

  await showModalBottomSheet<void>(
    context: context,
    isScrollControlled: true,
    showDragHandle: true,
    builder: (_) => Consumer(
      builder: (sheetContext, sheetRef, _) {
        final selection = sheetRef.watch(magicianSelectionProvider);
        final ctrl = sheetRef.read(magicianSelectionProvider.notifier);
        return MagicianEngineSelectorSheet(
          activeEngineId: selection.activeEngine.id,
          hashMb: selection.clampedHashMb,
          statusLabel: statusLabel,
          installedEngines: selection.installedEngines,
          downloadDir: downloadDir,
          onSelectEngine: (entry) {
            ctrl.selectEngine(entry);
            onEngineChanged?.call();
          },
          onHashChanged: (mb) {
            ctrl.setHashMb(mb);
            onEngineChanged?.call();
          },
          onEngineDownloaded: (entry, path, verified) {
            ctrl.registerDownloadedEngine(entry, path, verified: verified);
            onEngineChanged?.call();
          },
        );
      },
    ),
  );
}
