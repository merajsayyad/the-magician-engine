import 'dart:async';

import 'package:dartchess/dartchess.dart';
import 'package:fast_immutable_collections/fast_immutable_collections.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:lichess_mobile/src/model/common/chess.dart';
import 'package:lichess_mobile/src/model/common/eval.dart';
import 'package:lichess_mobile/src/model/engine/engine.dart';
import 'package:lichess_mobile/src/model/engine/engine_providers.dart';
import 'package:lichess_mobile/src/model/engine/engine_spec.dart';
import 'package:lichess_mobile/src/model/engine/magician_selection_provider.dart';
import 'package:lichess_mobile/src/model/engine/official_engine_catalog.dart';

/// Immutable config for the optional Stockfish Evaluation Bar sidecar.
///
/// Enforces tight mobile caps so dual-engine mode never lags or overheats
/// low-end devices:
/// - **1 thread** (clamped `1..2`)
/// - **<= 16 MB Hash** (clamped `1..16`)
/// - **MultiPV = 1** (Eval Bar only — PV moves/arrows stay on The Magician)
/// - **Debounced requests** (default `300 ms`, clamped `150..1000 ms`)
@immutable
class EvalBarSidecarConfig {
  const EvalBarSidecarConfig({
    required this.enabled,
    required this.threads,
    required this.hashMb,
    required this.debounceMs,
    this.multiPv = 1,
    this.spec = const StockfishSpec.light(),
  });

  final bool enabled;
  final int threads;
  final int hashMb;
  final int debounceMs;
  final int multiPv;
  final EngineSpec spec;

  @override
  bool operator ==(Object other) =>
      identical(this, other) ||
      other is EvalBarSidecarConfig &&
          other.enabled == enabled &&
          other.threads == threads &&
          other.hashMb == hashMb &&
          other.debounceMs == debounceMs &&
          other.multiPv == multiPv &&
          other.spec == spec;

  @override
  int get hashCode =>
      Object.hash(enabled, threads, hashMb, debounceMs, multiPv, spec);
}

/// Exposes the capped sidecar config driven by [magicianSelectionProvider].
final evalBarSidecarConfigProvider = Provider<EvalBarSidecarConfig>((ref) {
  final mag = ref.watch(magicianSelectionProvider);
  return EvalBarSidecarConfig(
    enabled: mag.dualEngineEvalBar,
    threads: mag.clampedEvalBarThreads,
    hashMb: mag.clampedEvalBarHashMb,
    debounceMs: mag.clampedEvalBarDebounceMs,
  );
}, name: 'EvalBarSidecarConfigProvider');

/// Lightweight debouncer for Eval Bar sidecar requests.
///
/// Cancels any pending evaluation request when a newer FEN arrives rapidly
/// (e.g., scrubbing moves or dragging pieces) or when disposed.
class EvalBarRequestDebouncer {
  EvalBarRequestDebouncer({required this.debounceMs});

  final int debounceMs;
  Timer? _timer;
  String? _lastScheduledFen;

  String? get lastScheduledFen => _lastScheduledFen;

  void schedule(Position position, void Function(Position pos) onFire) {
    final fen = position.fen;
    if (fen == _lastScheduledFen && (_timer?.isActive ?? false)) {
      return;
    }
    cancel();
    _lastScheduledFen = fen;
    _timer = Timer(Duration(milliseconds: debounceMs.clamp(150, 1000)), () {
      onFire(position);
    });
  }

  void cancel() {
    _timer?.cancel();
    _timer = null;
  }

  void dispose() {
    cancel();
    _lastScheduledFen = null;
  }
}

/// Evaluates positions strictly for the Evaluation Bar using capped Stockfish
/// while keeping **The Magician** as the primary MultiPV analysis/PV move engine.
///
/// Keyed by [Position]. Only activates when:
/// - `evalBarSidecarConfigProvider.enabled == true`
/// - `magicianSelectionProvider.activeEngine.id == kMagicianDefaultEngine.id`
/// - `position.outcome == null`
final evalBarSidecarEvalProvider = NotifierProvider.autoDispose
    .family<EvalBarSidecarController, LocalEval?, Position>(
      EvalBarSidecarController.new,
      name: 'EvalBarSidecarEvalProvider',
    );

class EvalBarSidecarController extends Notifier<LocalEval?> {
  EvalBarSidecarController(this.position);

  final Position position;

  static const _kSidecarGameKey = 'magician-eval-bar-sidecar';
  static const _kSidecarMinDepth = 6;
  static const _kSidecarMovetime = Duration(milliseconds: 1200);

  Search? _activeSearch;
  StreamSubscription<UciInfo>? _infoSub;
  int _generation = 0;

  @override
  LocalEval? build() {
    final config = ref.watch(evalBarSidecarConfigProvider);
    final activeEngineId = ref.watch(
      magicianSelectionProvider.select((s) => s.activeEngine.id),
    );

    final shouldRun = config.enabled &&
        activeEngineId == kMagicianDefaultEngine.id &&
        position is Chess &&
        position.outcome == null;

    if (!shouldRun) {
      return null;
    }

    // Hold the sidecar engine spec while this gauge is mounted and enabled.
    ref.watch(engineProvider(config.spec));

    final debouncer = EvalBarRequestDebouncer(debounceMs: config.debounceMs);
    final gen = ++_generation;

    ref.onDispose(() {
      if (_generation == gen) {
        _generation++;
      }
      _cancelActive();
      debouncer.dispose();
    });

    debouncer.schedule(position, (targetPos) {
      unawaited(_runEvaluation(targetPos, config, gen));
    });

    return null;
  }

  Future<void> _runEvaluation(
    Position targetPos,
    EvalBarSidecarConfig config,
    int gen,
  ) async {
    try {
      final engine = await ref.read(engineProvider(config.spec).future);
      if (!ref.mounted || gen != _generation) return;

      _cancelActive();

      final search = engine.search(
        SearchRequest(
          initialPosition: targetPos,
          moves: const IListConst([]),
          variant: Variant.standard,
          limit: const SearchLimit.movetime(_kSidecarMovetime),
          threads: config.threads,
          multiPv: config.multiPv,
          options: IMap({'Hash': '${config.hashMb}'}),
          game: _kSidecarGameKey,
        ),
      );
      _activeSearch = search;

      _infoSub = search.infos.listen(
        (info) {
          if (!ref.mounted || gen != _generation) return;
          if (info.multiPv != 1) return;
          if (info.depth < _kSidecarMinDepth && info.pv.isNotEmpty) return;
          if (info.isLowerBound || info.isUpperBound) return;

          final isMate = info.mate != null;
          final povEv = info.mate ?? info.cp;
          if (povEv == null) return;

          // Convert side-to-move score to White perspective to match EngineGauge.
          final whiteEv = targetPos.turn == Side.white ? povEv : -povEv;

          state = LocalEval(
            position: targetPos,
            searchTime: info.elapsed,
            depth: info.depth,
            nodes: info.nodes,
            cp: isMate ? null : whiteEv,
            mate: isMate ? whiteEv : null,
            pvs: const IListConst([]),
            millis: info.elapsed.inMilliseconds,
            threatMode: false,
          );
        },
        onError: (Object error, StackTrace _) {
          if (kDebugMode) {
            debugPrint('EvalBar sidecar stream error: $error');
          }
          if (ref.mounted && gen == _generation) {
            state = null;
          }
        },
      );
    } catch (error) {
      // Sidecar failure never breaks The Magician primary analysis;
      // EngineGauge silently falls back to The Magician/saved/server eval.
      if (kDebugMode) {
        debugPrint('EvalBar sidecar failed: $error');
      }
      if (ref.mounted && gen == _generation) {
        state = null;
      }
    }
  }

  void _cancelActive() {
    unawaited(_infoSub?.cancel());
    _infoSub = null;
    _activeSearch?.stop();
    _activeSearch = null;
  }
}
