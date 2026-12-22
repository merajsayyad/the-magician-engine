import 'dart:async';

import 'package:flutter/services.dart';

/// Offline stdin/stdout UCI transport for The Magician Engine v1.5.0
/// (and optional downloaded official UCI engines) backed by [MagicianUciChannel].
///
/// Strictly clamps Hash to [kMagicianMinHashMb, kMagicianMaxHashMb] (1..32 MB, default 16 MB).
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
  static const int kMagicianDefaultHashMb = 16;

  static const MethodChannel _methodChannel = MethodChannel(methodChannelName);
  static const EventChannel _eventChannel = EventChannel(eventChannelName);

  final String engineId;
  final int hashSizeInMb;
  final StreamController<String> _lines = StreamController<String>.broadcast();
  final Completer<String?> _death = Completer<String?>();
  StreamSubscription<dynamic>? _eventSub;
  bool _disposing = false;

  Stream<String> get lines => _lines.stream;
  Future<String?> get death => _death.future;
  bool get isDead => _death.isCompleted;

  static int clampHashMb(int value) => value.clamp(kMagicianMinHashMb, kMagicianMaxHashMb);

  /// Starts the engine and resolves after strict `uci -> uciok -> setoption -> isready -> readyok`.
  static Future<MagicianTransport> connect({
    String engineId = 'the-magician-v1.5.0',
    String? binaryPath,
    int hashSizeInMb = kMagicianDefaultHashMb,
  }) async {
    final clamped = clampHashMb(hashSizeInMb);
    final transport = MagicianTransport._(engineId, clamped);
    try {
      await _methodChannel.invokeMethod<String>('start', {
        'hashMb': clamped,
        if (binaryPath != null && binaryPath.isNotEmpty) 'binaryPath': binaryPath,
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

  Future<void> dispose() async {
    if (_disposing) return;
    _disposing = true;
    await _eventSub?.cancel();
    _eventSub = null;
    try {
      await _methodChannel.invokeMethod<void>('dispose');
    } catch (_) {
      // Ignore teardown errors during shutdown.
    } finally {
      _die(null);
    }
  }

  void _onEvent(dynamic event) {
    if (event is! String) return;
    if (event == '__ENGINE_EXIT__') {
      _die('UCI engine exited unexpectedly');
      return;
    }
    if (!_lines.isClosed) {
      _lines.add(event);
    }
  }

  void _die(String? reason) {
    if (!_death.isCompleted) {
      _death.complete(reason);
    }
    if (!_lines.isClosed) {
      _lines.close();
    }
  }
}
