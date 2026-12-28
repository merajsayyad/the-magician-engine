import 'dart:io';

import 'package:lichess_mobile/src/model/engine/magician_transport.dart';
import 'package:lichess_mobile/src/model/engine/official_engine_catalog.dart';
import 'package:material_ui/material_ui.dart';

/// Touch-first Material 3 bottom sheet for selecting the Game Analysis engine:
/// - Pinned default: **Stockfish 19 (`sf_19`)** with Threads (`1–2`) & Hash (`1–64 MB`) guardrails.
/// - Built-in offline classic: **The Magician 2.0.1** (zero NNUE, `1–32 MB`).
/// - Built-in **Leela Chess Zero (Lc0)** (weights warning) & Stockfish Light.
/// - Verified official GitHub release downloads (`sf_19`).
class MagicianEngineSelectorSheet extends StatefulWidget {
  const MagicianEngineSelectorSheet({
    super.key,
    required this.activeEngineId,
    required this.hashMb,
    required this.statusLabel,
    required this.installedEngines,
    required this.downloadDir,
    required this.onSelectEngine,
    required this.onHashChanged,
    required this.onEngineDownloaded,
    this.threads = MagicianTransport.kDefaultThreads,
    this.onThreadsChanged,
    this.onVerifyEngine,
  });

  final String activeEngineId;
  final int hashMb;
  final int threads;
  final String statusLabel;
  final List<OfficialEngineEntry> installedEngines;
  final Directory downloadDir;
  final ValueChanged<OfficialEngineEntry> onSelectEngine;
  final ValueChanged<int> onHashChanged;
  final ValueChanged<int>? onThreadsChanged;
  final void Function(OfficialEngineEntry entry, String path, bool verified) onEngineDownloaded;

  /// Optional custom UCI handshake verifier invoked after download/extraction.
  /// Defaults to probing `uci -> uciok -> setoption -> isready -> readyok` via [MagicianTransport].
  final Future<bool> Function(OfficialEngineEntry entry, String path)? onVerifyEngine;

  @override
  State<MagicianEngineSelectorSheet> createState() => _MagicianEngineSelectorSheetState();
}

class _MagicianEngineSelectorSheetState extends State<MagicianEngineSelectorSheet> {
  final OfficialEngineDownloader _downloader = OfficialEngineDownloader();
  late double _draftHashMb = _clampForActive(widget.hashMb).toDouble();
  late int _draftThreads = MagicianTransport.clampThreads(widget.threads);
  String? _downloadingId;
  DownloadProgress? _progress;
  String? _errorBanner;

  OfficialEngineEntry get _activeEntry {
    for (final eng in kOfficialEngineCatalog) {
      if (eng.id == widget.activeEngineId && eng.isBuiltIn) return eng;
    }
    for (final eng in widget.installedEngines) {
      if (eng.id == widget.activeEngineId) return eng;
    }
    return kStockfish19DefaultEngine;
  }

  int _clampForActive(int value) {
    final active = _activeEntry;
    return MagicianTransport.clampHashMb(
      value,
      maxHashMb: active.maxHashMb,
    ).clamp(active.minHashMb, active.maxHashMb);
  }

  @override
  void didUpdateWidget(covariant MagicianEngineSelectorSheet oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.hashMb != widget.hashMb || oldWidget.activeEngineId != widget.activeEngineId) {
      _draftHashMb = _clampForActive(widget.hashMb).toDouble();
    }
    if (oldWidget.threads != widget.threads) {
      _draftThreads = MagicianTransport.clampThreads(widget.threads);
    }
  }

  @override
  void dispose() {
    _downloader.dispose();
    super.dispose();
  }

  Future<bool> _verifyUciHandshake(OfficialEngineEntry entry, String path) async {
    MagicianTransport? probe;
    try {
      if (widget.onVerifyEngine != null) {
        return await widget.onVerifyEngine!(entry, path);
      }
      probe = await MagicianTransport.connect(
        engineId: entry.id,
        binaryPath: path,
        hashSizeInMb: MagicianTransport.clampHashMb(
          entry.defaultHashMb,
          maxHashMb: entry.maxHashMb,
        ),
        threads: MagicianTransport.kDefaultThreads,
      );
      return true;
    } catch (_) {
      return false;
    } finally {
      await probe?.dispose();
    }
  }

  Future<void> _startDownload(OfficialEngineEntry entry) async {
    setState(() {
      _downloadingId = entry.id;
      _progress = const DownloadProgress(receivedBytes: 0, totalBytes: -1, phase: 'Connecting…');
      _errorBanner = null;
    });

    final result = await _downloader.download(
      entry: entry,
      targetDir: widget.downloadDir,
      onProgress: (p) {
        if (!mounted) return;
        setState(() => _progress = p);
      },
    );

    if (!mounted) return;
    if (result.filePath == null) {
      setState(() {
        _downloadingId = null;
        _progress = null;
        _errorBanner = result.error ?? 'Using Stockfish 19 (sf_19) as fallback.';
      });
      widget.onSelectEngine(kStockfish19DefaultEngine);
      return;
    }

    setState(() {
      _progress = const DownloadProgress(
        receivedBytes: 0,
        totalBytes: -1,
        phase: 'Probing UCI handshake…',
      );
    });
    final handshakeOk = await _verifyUciHandshake(entry, result.filePath!);
    if (!mounted) return;

    setState(() {
      _downloadingId = null;
      _progress = null;
    });

    if (handshakeOk) {
      widget.onEngineDownloaded(entry, result.filePath!, result.sha256Verified);
    } else {
      try {
        final badFile = File(result.filePath!);
        if (await badFile.exists()) await badFile.delete();
      } catch (_) {}
      setState(() {
        _errorBanner =
            '${entry.name} failed UCI handshake verification and was removed. Using Stockfish 19 (sf_19) as fallback.';
      });
      widget.onSelectEngine(kStockfish19DefaultEngine);
    }
  }

  Widget _selectionIcon(BuildContext context, bool selected) => Icon(
    selected ? Icons.radio_button_checked : Icons.radio_button_off,
    color: selected ? Theme.of(context).colorScheme.primary : null,
  );

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final isDefaultActive = widget.activeEngineId == kStockfish19DefaultEngine.id;
    final otherBuiltIn = kOfficialEngineCatalog
        .where((e) => e.isBuiltIn && e.id != kStockfish19DefaultEngine.id)
        .toList();
    final downloadable = kOfficialEngineCatalog.where((e) => !e.isBuiltIn).toList();
    final hasRange = _activeEntry.maxHashMb > _activeEntry.minHashMb;
    final showThreads = widget.onThreadsChanged != null;

    return SafeArea(
      child: ConstrainedBox(
        constraints: BoxConstraints(maxHeight: MediaQuery.sizeOf(context).height * 0.9),
        child: ListView(
          shrinkWrap: true,
          padding: const EdgeInsets.fromLTRB(16, 8, 16, 20),
          children: [
            Row(
              children: [
                Expanded(
                  child: Text('Analysis Engine', style: theme.textTheme.titleLarge),
                ),
                IconButton(
                  icon: const Icon(Icons.close),
                  tooltip: 'Close',
                  constraints: const BoxConstraints(minWidth: 48, minHeight: 48),
                  onPressed: () => Navigator.of(context).pop(),
                ),
              ],
            ),
            const SizedBox(height: 8),
            Text('PINNED DEFAULT', style: theme.textTheme.labelSmall),
            const SizedBox(height: 6),
            Card(
              child: Padding(
                padding: const EdgeInsets.all(12),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    ListTile(
                      contentPadding: EdgeInsets.zero,
                      minVerticalPadding: 8,
                      leading: _selectionIcon(context, isDefaultActive),
                      title: Text(
                        '${kStockfish19DefaultEngine.name} (${kStockfish19DefaultEngine.version})',
                      ),
                      subtitle: Text(
                        '${kStockfish19DefaultEngine.subtitle} · Threads 1–2 · Hash 1–64 MB',
                      ),
                      trailing: Chip(
                        label: Text(isDefaultActive ? widget.statusLabel : 'Ready'),
                      ),
                      onTap: () => widget.onSelectEngine(kStockfish19DefaultEngine),
                    ),
                    const SizedBox(height: 8),
                    Row(
                      mainAxisAlignment: MainAxisAlignment.spaceBetween,
                      children: [
                        Text('Hash (MB · ${_activeEntry.name})'),
                        Text('${_draftHashMb.round()} MB'),
                      ],
                    ),
                    Slider(
                      value: _draftHashMb.clamp(
                        _activeEntry.minHashMb.toDouble(),
                        _activeEntry.maxHashMb.toDouble(),
                      ),
                      min: _activeEntry.minHashMb.toDouble(),
                      max: _activeEntry.maxHashMb.toDouble(),
                      divisions: hasRange
                          ? (_activeEntry.maxHashMb - _activeEntry.minHashMb).clamp(1, 255)
                          : null,
                      label: '${_draftHashMb.round()} MB',
                      semanticFormatterCallback: (v) =>
                          '${_activeEntry.name} hash size, ${v.round()} megabytes, adjustable from ${_activeEntry.minHashMb} to ${_activeEntry.maxHashMb}',
                      onChanged: hasRange ? (v) => setState(() => _draftHashMb = v) : null,
                      onChangeEnd: hasRange
                          ? (v) => widget.onHashChanged(_clampForActive(v.round()))
                          : null,
                    ),
                    if (showThreads) ...[
                      const SizedBox(height: 4),
                      Row(
                        mainAxisAlignment: MainAxisAlignment.spaceBetween,
                        children: [
                          const Text('Threads (Guardrail 1–2)'),
                          Text('$_draftThreads'),
                        ],
                      ),
                      Slider(
                        value: _draftThreads.toDouble(),
                        min: MagicianTransport.kMinThreads.toDouble(),
                        max: MagicianTransport.kMaxThreads.toDouble(),
                        divisions: MagicianTransport.kMaxThreads - MagicianTransport.kMinThreads,
                        label: '$_draftThreads',
                        semanticFormatterCallback: (v) =>
                            'Engine threads, ${v.round()}, adjustable from ${MagicianTransport.kMinThreads} to ${MagicianTransport.kMaxThreads}',
                        onChanged: (v) => setState(
                          () => _draftThreads = MagicianTransport.clampThreads(v.round()),
                        ),
                        onChangeEnd: (v) => widget.onThreadsChanged?.call(
                          MagicianTransport.clampThreads(v.round()),
                        ),
                      ),
                    ],
                  ],
                ),
              ),
            ),
            if (_errorBanner != null) ...[
              const SizedBox(height: 12),
              Semantics(
                liveRegion: true,
                child: Card(
                  color: theme.colorScheme.errorContainer,
                  child: Padding(
                    padding: const EdgeInsets.all(12),
                    child: Text(
                      _errorBanner!,
                      style: TextStyle(color: theme.colorScheme.onErrorContainer),
                    ),
                  ),
                ),
              ),
            ],
            if (otherBuiltIn.isNotEmpty) ...[
              const SizedBox(height: 16),
              Text('BUILT-IN ENGINES', style: theme.textTheme.labelSmall),
              const SizedBox(height: 6),
              for (final eng in otherBuiltIn)
                ListTile(
                  minTileHeight: 48,
                  leading: _selectionIcon(context, widget.activeEngineId == eng.id),
                  title: Text(
                    eng.id == kMagicianClassicEngine.id
                        ? '${eng.name} v${eng.version}'
                        : eng.name,
                  ),
                  subtitle: Text(eng.subtitle),
                  onTap: () => widget.onSelectEngine(eng),
                ),
            ],
            if (widget.installedEngines.any((e) => !e.isBuiltIn)) ...[
              const SizedBox(height: 16),
              Text('INSTALLED ENGINES', style: theme.textTheme.labelSmall),
              const SizedBox(height: 6),
              for (final eng in widget.installedEngines.where((e) => !e.isBuiltIn))
                ListTile(
                  minTileHeight: 48,
                  leading: _selectionIcon(context, widget.activeEngineId == eng.id),
                  title: Text('${eng.name} (${eng.version})'),
                  subtitle: Text(eng.subtitle),
                  onTap: () => widget.onSelectEngine(eng),
                ),
            ],
            const SizedBox(height: 16),
            Text('OFFICIAL ENGINE DOWNLOADS', style: theme.textTheme.labelSmall),
            const SizedBox(height: 6),
            for (final entry in downloadable)
              Card(
                child: Padding(
                  padding: const EdgeInsets.all(12),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    children: [
                      Text('${entry.name} (${entry.version})', style: theme.textTheme.titleSmall),
                      Text(
                        '${entry.subtitle}${entry.approxSizeMb != null ? ' · ~${entry.approxSizeMb} MB' : ''}',
                        style: theme.textTheme.bodySmall,
                      ),
                      const SizedBox(height: 10),
                      if (entry.isSourceOnly)
                        Text(
                          entry.availabilityNote ??
                              'No official prebuilt Android arm64 binary available.',
                          style: theme.textTheme.bodySmall?.copyWith(
                            color: theme.colorScheme.onSurfaceVariant,
                          ),
                        )
                      else if (_downloadingId == entry.id) ...[
                        LinearProgressIndicator(value: _progress?.fraction),
                        const SizedBox(height: 6),
                        Row(
                          children: [
                            Expanded(
                              child: Text(_progress?.phase ?? 'Downloading…'),
                            ),
                            TextButton(
                              onPressed: _downloader.cancel,
                              child: const Text('Cancel'),
                            ),
                          ],
                        ),
                      ] else
                        FilledButton(
                          style: FilledButton.styleFrom(minimumSize: const Size.fromHeight(48)),
                          onPressed: _downloadingId == null ? () => _startDownload(entry) : null,
                          child: const Text('Download & Verify'),
                        ),
                    ],
                  ),
                ),
              ),
          ],
        ),
      ),
    );
  }
}
