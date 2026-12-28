import 'dart:async';

import 'package:flutter/services.dart';
import 'package:lichess_mobile/src/model/engine/engine_diagnostics.dart';
import 'package:lichess_mobile/src/model/engine/engine_failure.dart';
import 'package:lichess_mobile/src/model/engine/engine_spec.dart';
import 'package:lichess_mobile/src/model/engine/engine_transport.dart';

/// Offline stdin/stdout UCI transport for The Magician Engine v2.0.0
/// (and optional downloaded official UCI engines) backed by [MagicianUciChannel].
///
/// Strictly clamps Hash to [kMagicianMinHashMb, kMagicianMaxHashMb] (1..32 MB, default 16 MB).
/// Enforces single-flight teardown, forwards Chaos & MultiPV on startup, and applies
/// trailing throttling to high-frequency `info ` updates.
class MagicianTransport {
  MagicianTransport._(this.engineId, this.hashSizeInMb) {
    _eventSub = _eventChannel.receiveBroadcastStream().listen(
      _onEvent,
      onError: (Object err) => _die(err.toString()),
      onDone: () => _die(null),
    );
  }

  static const methodChannelName = 'org.lichess.mobile/magician_uci';
  static const eventChannelName = 'org.lichess.mobile/magician_uci_events';
  static const int kMagicianMinHashMb = 1;
  static const int kMagicianMaxHashMb = 32;
  static const int kStockfishMaxHashMb = 64;
  static const int kMagicianDefaultHashMb = 16;
  static const int kMinThreads = 1;
  static const int kMaxThreads = 2;
  static const int kDefaultThreads = 1;
  static const int kMagicianMinMultiPv = 1;
  static const int kMagicianMaxMultiPv = 10;
  static const int kMagicianDefaultMultiPv = 5;
  static const int kMagicianMinChaos = 0;
  static const int kMagicianMaxChaos = 100;
  static const int kMagicianDefaultChaos = 25;
  static const int kMagicianMinDepth = 6;
  static const int kMagicianMaxDepth = 24;
  static const int kMagicianDefaultDepth = 16;
  static const Duration kInfoThrottleWindow = Duration(milliseconds: 60);
  static final RegExp _multiPvRe = RegExp(r'\bmultipv\s+(\d+)\b');

  static int clampThreads(int value) => value.clamp(kMinThreads, kMaxThreads);

  static int clampMultiPv(int value) =>
      value.clamp(kMagicianMinMultiPv, kMagicianMaxMultiPv);

  static int clampChaos(int value) =>
      value.clamp(kMagicianMinChaos, kMagicianMaxChaos);

  static int clampDepth(int value) =>
      value.clamp(kMagicianMinDepth, kMagicianMaxDepth);

  static const MethodChannel _methodChannel = MethodChannel(methodChannelName);
  static const EventChannel _eventChannel = EventChannel(eventChannelName);

  final String engineId;
  final int hashSizeInMb;
  final StreamController<String> _lines = StreamController<String>.broadcast();
  final Completer<String?> _death = Completer<String?>();
  StreamSubscription<dynamic>? _eventSub;
  bool _disposing = false;
  Future<void>? _disposeFuture;

  Timer? _infoThrottleTimer;
  final Map<int, String> _pendingInfoByPv = <int, String>{};

  Stream<String> get lines => _lines.stream;
  Future<String?> get death => _death.future;
  bool get isDead => _death.isCompleted;

  static int clampHashMb(int value, {int maxHashMb = kMagicianMaxHashMb}) =>
      value.clamp(kMagicianMinHashMb, maxHashMb);

  /// Starts the engine and resolves after strict `uci -> uciok -> setoption -> isready -> readyok`.
  static Future<MagicianTransport> connect({
    String engineId = 'stockfish-19-sf19',
    String? binaryPath,
    String? binaryName,
    bool preferStockfish = true,
    int threads = kDefaultThreads,
    int hashSizeInMb = kMagicianDefaultHashMb,
    int multiPv = kMagicianDefaultMultiPv,
    int chaos = kMagicianDefaultChaos,
  }) async {
    final maxHash = engineId == 'stockfish-19-sf19'
        ? kStockfishMaxHashMb
        : kMagicianMaxHashMb;
    final clampedThreads = clampThreads(threads);
    final clamped = clampHashMb(hashSizeInMb, maxHashMb: maxHash);
    final clampedMultiPv = clampMultiPv(multiPv);
    final clampedChaos = clampChaos(chaos);
    final transport = MagicianTransport._(engineId, clamped);
    try {
      await _methodChannel.invokeMethod<String>('start', {
        'threads': clampedThreads,
        'hashMb': clamped,
        'multiPv': clampedMultiPv,
        'chaos': clampedChaos,
        'preferStockfish': preferStockfish,
        if (binaryPath != null && binaryPath.isNotEmpty) 'binaryPath': binaryPath,
        if (binaryName != null && binaryName.isNotEmpty) 'binaryName': binaryName,
      });
      return transport;
    } catch (e) {
      await transport.dispose();
      rethrow;
    }
  }

  Future<void> send(String command) async {
    if (_disposing || isDead) return;
    final trimmed = command.trim();
    if (trimmed.isEmpty || trimmed.contains('\n') || trimmed.contains('\r')) {
      throw ArgumentError('UCI command must be a single non-empty line');
    }
    try {
      await _methodChannel.invokeMethod<void>('send', {'command': trimmed});
    } catch (e) {
      _die(e.toString());
    }
  }

  Future<void> stop() => send('stop');

  Future<void> dispose() {
    if (_disposeFuture != null) return _disposeFuture!;
    _disposing = true;
    _cancelInfoThrottle();
    return _disposeFuture = () async {
      await _eventSub?.cancel();
      _eventSub = null;
      try {
        await _methodChannel.invokeMethod<void>('dispose');
      } catch (_) {
        // Ignore teardown errors during shutdown.
      } finally {
        _die(null);
      }
    }();
  }

  void _onEvent(dynamic event) {
    if (event is! String) return;
    if (event.startsWith('__ENGINE_EXIT__')) {
      _flushPendingInfo();
      final detail = event.contains(':') ? event.split(':').last : 'unknown';
      _die('UCI engine exited unexpectedly (reason=$detail)');
      return;
    }
    if (event.startsWith('bestmove')) {
      _flushPendingInfo();
      _emitLine(event);
      return;
    }
    if (event.startsWith('info ')) {
      _emitInfoThrottled(event);
      return;
    }
    _emitLine(event);
  }

  static int _parseMultiPv(String line) {
    final match = _multiPvRe.firstMatch(line);
    if (match == null) return 1;
    return int.tryParse(match.group(1)!) ?? 1;
  }

  void _emitInfoThrottled(String line) {
    final pvIndex = _parseMultiPv(line);
    if (_infoThrottleTimer == null) {
      _emitLine(line);
      _infoThrottleTimer = Timer(kInfoThrottleWindow, _onInfoThrottleDone);
    } else {
      _pendingInfoByPv[pvIndex] = line;
    }
  }

  void _onInfoThrottleDone() {
    _infoThrottleTimer = null;
    if (_pendingInfoByPv.isNotEmpty) {
      final pending = _pendingInfoByPv.values.toList(growable: false);
      _pendingInfoByPv.clear();
      for (final line in pending) {
        _emitLine(line);
      }
      _infoThrottleTimer = Timer(kInfoThrottleWindow, _onInfoThrottleDone);
    }
  }

  void _flushPendingInfo() {
    final pending = _pendingInfoByPv.isNotEmpty
        ? _pendingInfoByPv.values.toList(growable: false)
        : const <String>[];
    _cancelInfoThrottle();
    for (final line in pending) {
      _emitLine(line);
    }
  }

  void _cancelInfoThrottle() {
    _infoThrottleTimer?.cancel();
    _infoThrottleTimer = null;
    _pendingInfoByPv.clear();
  }

  void _emitLine(String line) {
    if (!_lines.isClosed) {
      _lines.add(line);
    }
  }

  void _die(String? reason) {
    _cancelInfoThrottle();
    if (!_death.isCompleted) {
      _death.complete(reason);
    }
    if (!_lines.isClosed) {
      _lines.close();
    }
  }
}

/// Adapts [MagicianTransport] to Lichess Mobile's native [EngineTransport] contract
/// so [EngineFactory] and [PositionEvaluator] drive The Magician v2.0.0 directly.
class MagicianEngineTransport implements EngineTransport {
  MagicianEngineTransport._(this.spec, this._inner) {
    _controller.onListen = _replayStartupLines;
    _sub = _inner.lines.listen(
      _receive,
      onError: (Object err, StackTrace st) {
        _die(
          EngineFailure(
            kind: EngineFailureKind.runtime,
            message: 'Magician UCI stream error',
            engine: spec.label,
            error: err,
            stackTrace: st,
          ),
        );
      },
      onDone: () => _die(null),
    );
    unawaited(
      _inner.death.then((reason) {
        if (reason == null || _disposing) {
          _die(null);
        } else {
          _die(
            EngineFailure(
              kind: EngineFailureKind.runtime,
              message: reason,
              engine: spec.label,
            ),
          );
        }
      }),
    );
  }

  @override
  final MagicianSpec spec;
  final MagicianTransport _inner;
  final StreamController<String> _controller = StreamController<String>.broadcast();
  final Completer<EngineFailure?> _death = Completer<EngineFailure?>();
  final List<String> _startupLines = [];
  StreamSubscription<String>? _sub;
  bool _replayed = false;
  bool _disposing = false;
  Future<void>? _disposal;

  static Future<MagicianEngineTransport> connect(MagicianSpec spec) async {
    final maxHash = spec.engineId == 'stockfish-19-sf19'
        ? MagicianTransport.kStockfishMaxHashMb
        : MagicianTransport.kMagicianMaxHashMb;
    final inner = await MagicianTransport.connect(
      engineId: spec.engineId,
      binaryPath: spec.binaryPath,
      binaryName: spec.binaryName,
      preferStockfish: spec.engineId != 'the-magician-v2.0.1',
      threads: MagicianTransport.clampThreads(spec.threads),
      hashSizeInMb: MagicianTransport.clampHashMb(spec.hashMb, maxHashMb: maxHash),
      multiPv: MagicianTransport.clampMultiPv(spec.multiPv),
      chaos: MagicianTransport.clampChaos(spec.chaos),
    );
    return MagicianEngineTransport._(spec, inner);
  }

  @override
  Stream<String> get lines => _controller.stream;

  @override
  Future<EngineFailure?> get death => _death.future;

  @override
  bool get isDead => _death.isCompleted;

  @override
  EngineDiagnostics? get diagnostics => null;

  @override
  void send(String command) {
    if (_disposing || isDead) return;
    unawaited(_inner.send(command));
  }

  @override
  Future<void> dispose() {
    if (_disposal != null) return _disposal!;
    _disposing = true;
    return _disposal = () async {
      await _sub?.cancel();
      _sub = null;
      await _inner.dispose();
      _die(null);
      if (!_controller.isClosed) {
        await _controller.close();
      }
    }();
  }

  void _replayStartupLines() {
    if (_replayed) return;
    _replayed = true;
    for (final line in _startupLines) {
      if (!_controller.isClosed) {
        _controller.add(line);
      }
    }
    _startupLines.clear();
  }

  void _receive(String line) {
    if (_controller.isClosed) return;
    final trimmed = line.trim();
    if (trimmed.isEmpty) return;
    if (_replayed) {
      _controller.add(trimmed);
    } else {
      _startupLines.add(trimmed);
    }
  }

  void _die(EngineFailure? failure) {
    if (_death.isCompleted) return;
    _death.complete(failure);
    if (!_controller.isClosed) {
      _controller.close();
    }
  }
}
