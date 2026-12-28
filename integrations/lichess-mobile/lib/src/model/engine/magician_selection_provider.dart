import 'dart:io';

import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:lichess_mobile/src/model/engine/magician_pv_harness.dart';
import 'package:lichess_mobile/src/model/engine/magician_transport.dart';
import 'package:lichess_mobile/src/model/engine/official_engine_catalog.dart';
import 'package:lichess_mobile/src/view/engine/magician_engine_selector.dart';
import 'package:material_ui/material_ui.dart';
import 'package:path_provider/path_provider.dart';

/// Immutable state for the active local analysis engine & Magician Mode harness.
///
/// Defaults strictly to [kStockfish19DefaultEngine] (Stockfish 19 `sf_19`,
/// bundled `libstockfish19.so`, Threads clamped `1–2` default `1`,
/// Hash clamped `1–64 MB` default `16 MB`) with [MagicianMode.balanced].
class MagicianSelectionState {
  const MagicianSelectionState({
    this.activeEngine = kStockfish19DefaultEngine,
    this.magicianMode = MagicianMode.balanced,
    this.threads = MagicianTransport.kDefaultThreads,
    this.hashMb = 16,
    this.displayPvCount = 5,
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
  final MagicianMode magicianMode;
  final int threads;
  final int hashMb;
  final int displayPvCount;
  final int targetDepth;
  final int chaos;

  /// Dual-Engine Analysis Split:
  /// When true, the primary engine drives MultiPV move/arrow lines while
  /// lightweight built-in Stockfish drives ONLY the Evaluation Bar with tight
  /// mobile caps (1 thread, <= 16 MB Hash, debounced requests).
  final bool dualEngineEvalBar;
  final int evalBarDebounceMs;
  final int evalBarMaxThreads;
  final int evalBarMaxHashMb;

  final List<OfficialEngineEntry> installedEngines;
  final Map<String, String> installedPaths;

  /// Binary path for the active downloaded UCI engine, or null for bundled native libraries.
  String? get activeBinaryPath =>
      activeEngine.isBuiltIn ? null : installedPaths[activeEngine.id];

  bool get isStockfish19Default => activeEngine.id == kStockfish19DefaultEngine.id;
  bool get isMagicianClassic => activeEngine.id == kMagicianClassicEngine.id;

  int get clampedThreads => MagicianTransport.clampThreads(threads);

  int get clampedHashMb => MagicianTransport.clampHashMb(
    hashMb,
    maxHashMb: activeEngine.maxHashMb,
  ).clamp(activeEngine.minHashMb, activeEngine.maxHashMb);

  int get clampedDisplayPvCount => displayPvCount.clamp(1, 5);
  int get clampedDepth => MagicianTransport.clampDepth(targetDepth);
  int get clampedChaos => MagicianTransport.clampChaos(chaos);
  int get clampedEvalBarHashMb => evalBarMaxHashMb.clamp(1, 16);
  int get clampedEvalBarThreads => evalBarMaxThreads.clamp(1, 2);
  int get clampedEvalBarDebounceMs => evalBarDebounceMs.clamp(150, 1000);

  MagicianSelectionState copyWith({
    OfficialEngineEntry? activeEngine,
    MagicianMode? magicianMode,
    int? threads,
    int? hashMb,
    int? displayPvCount,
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
    magicianMode: magicianMode ?? this.magicianMode,
    threads: threads ?? this.threads,
    hashMb: hashMb ?? this.hashMb,
    displayPvCount: displayPvCount ?? this.displayPvCount,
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
    final nextHash = MagicianTransport.clampHashMb(
      entry.defaultHashMb,
      maxHashMb: entry.maxHashMb,
    ).clamp(entry.minHashMb, entry.maxHashMb);
    state = state.copyWith(activeEngine: entry, hashMb: nextHash);
  }

  void setMagicianMode(MagicianMode mode) {
    state = state.copyWith(magicianMode: mode);
  }

  void setThreads(int threads) {
    state = state.copyWith(threads: MagicianTransport.clampThreads(threads));
  }

  void setDisplayPvCount(int count) {
    state = state.copyWith(displayPvCount: count.clamp(1, 5));
  }

  void setHashMb(int hashMb) {
    final active = state.activeEngine;
    final clamped = MagicianTransport.clampHashMb(
      hashMb,
      maxHashMb: active.maxHashMb,
    ).clamp(active.minHashMb, active.maxHashMb);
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
      hashMb: MagicianTransport.clampHashMb(
        updatedEntry.defaultHashMb,
        maxHashMb: updatedEntry.maxHashMb,
      ).clamp(updatedEntry.minHashMb, updatedEntry.maxHashMb),
      installedEngines: nextList,
      installedPaths: nextPaths,
    );
  }

  /// Falls back to [kStockfish19DefaultEngine], or keeps [kMagicianClassicEngine]
  /// if it was explicitly requested or is currently selected.
  void fallbackToMagician({bool preferClassic = false}) {
    final target = preferClassic || state.isMagicianClassic
        ? kMagicianClassicEngine
        : kStockfish19DefaultEngine;
    state = state.copyWith(
      activeEngine: target,
      hashMb: MagicianTransport.clampHashMb(
        target.defaultHashMb,
        maxHashMb: target.maxHashMb,
      ).clamp(target.minHashMb, target.maxHashMb),
      threads: MagicianTransport.kDefaultThreads,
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
          threads: selection.clampedThreads,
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
          onThreadsChanged: (t) {
            ctrl.setThreads(t);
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
