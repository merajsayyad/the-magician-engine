import 'dart:io';

import 'package:flutter/material.dart';
import 'package:lichess_mobile/src/model/engine/magician_transport.dart';
import 'package:lichess_mobile/src/model/engine/official_engine_catalog.dart';

/// Touch-first Material 3 bottom sheet for selecting analysis engine
/// (The Magician v1.5.0 pinned first & default) and downloading official UCI engines.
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
  });

  final String activeEngineId;
  final int hashMb;
  final String statusLabel;
  final List<OfficialEngineEntry> installedEngines;
  final Directory downloadDir;
  final ValueChanged<OfficialEngineEntry> onSelectEngine;
  final ValueChanged<int> onHashChanged;
  final void Function(OfficialEngineEntry entry, String path, bool verified) onEngineDownloaded;

  @override
  State<MagicianEngineSelectorSheet> createState() => _MagicianEngineSelectorSheetState();
}

class _MagicianEngineSelectorSheetState extends State<MagicianEngineSelectorSheet> {
  final OfficialEngineDownloader _downloader = OfficialEngineDownloader();
  late double _draftHashMb = MagicianTransport.clampHashMb(widget.hashMb).toDouble();
  String? _downloadingId;
  DownloadProgress? _progress;
  String? _errorBanner;

  @override
  void didUpdateWidget(covariant MagicianEngineSelectorSheet oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.hashMb != widget.hashMb) {
      _draftHashMb = MagicianTransport.clampHashMb(widget.hashMb).toDouble();
    }
  }

  @override
  void dispose() {
    _downloader.dispose();
    super.dispose();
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
    setState(() {
      _downloadingId = null;
      _progress = null;
    });

    if (result.filePath != null) {
      widget.onEngineDownloaded(entry, result.filePath!, result.sha256Verified);
    } else {
      setState(() => _errorBanner = result.error ?? 'Using The Magician v1.5.0 as fallback.');
      widget.onSelectEngine(kMagicianDefaultEngine);
    }
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final isMagicianActive = widget.activeEngineId == kMagicianDefaultEngine.id;
    final downloadable = kOfficialEngineCatalog.where((e) => !e.isBuiltIn).toList();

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
                      leading: Radio<String>(
                        value: kMagicianDefaultEngine.id,
                        groupValue: widget.activeEngineId,
                        onChanged: (_) => widget.onSelectEngine(kMagicianDefaultEngine),
                      ),
                      title: Text('${kMagicianDefaultEngine.name} v${kMagicianDefaultEngine.version}'),
                      subtitle: Text(kMagicianDefaultEngine.subtitle),
                      trailing: Chip(
                        label: Text(isMagicianActive ? widget.statusLabel : 'Ready'),
                      ),
                      onTap: () => widget.onSelectEngine(kMagicianDefaultEngine),
                    ),
                    const SizedBox(height: 8),
                    Row(
                      mainAxisAlignment: MainAxisAlignment.spaceBetween,
                      children: [
                        const Text('Hash (MB)'),
                        Text('${_draftHashMb.round()} MB'),
                      ],
                    ),
                    Slider(
                      value: _draftHashMb,
                      min: MagicianTransport.kMagicianMinHashMb.toDouble(),
                      max: MagicianTransport.kMagicianMaxHashMb.toDouble(),
                      divisions:
                          MagicianTransport.kMagicianMaxHashMb - MagicianTransport.kMagicianMinHashMb,
                      label: '${_draftHashMb.round()} MB',
                      semanticFormatterCallback: (v) =>
                          'The Magician hash size, ${v.round()} megabytes, adjustable from 1 to 32',
                      onChanged: (v) => setState(() => _draftHashMb = v),
                      onChangeEnd: (v) =>
                          widget.onHashChanged(MagicianTransport.clampHashMb(v.round())),
                    ),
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
            if (widget.installedEngines.any((e) => !e.isBuiltIn)) ...[
              const SizedBox(height: 16),
              Text('INSTALLED ENGINES', style: theme.textTheme.labelSmall),
              const SizedBox(height: 6),
              for (final eng in widget.installedEngines.where((e) => !e.isBuiltIn))
                ListTile(
                  minTileHeight: 48,
                  leading: Radio<String>(
                    value: eng.id,
                    groupValue: widget.activeEngineId,
                    onChanged: (_) => widget.onSelectEngine(eng),
                  ),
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
                      if (_downloadingId == entry.id) ...[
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
