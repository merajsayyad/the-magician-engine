import 'dart:async';
import 'dart:io';

import 'package:crypto/crypto.dart';

/// Descriptor for an engine in the Lichess Mobile × The Magician selector.
class OfficialEngineEntry {
  const OfficialEngineEntry({
    required this.id,
    required this.name,
    required this.version,
    required this.isBuiltIn,
    required this.subtitle,
    this.downloadUrl,
    this.expectedSha256,
    this.approxSizeMb,
    this.defaultHashMb = 16,
    this.minHashMb = 1,
    this.maxHashMb = 32,
  });

  final String id;
  final String name;
  final String version;
  final bool isBuiltIn;
  final String subtitle;

  /// Must be an HTTPS URL under `https://github.com/<org>/<repo>/releases/download/...`.
  final String? downloadUrl;

  /// Optional pinned lowercase hex SHA-256 digest for integrity verification.
  final String? expectedSha256;
  final int? approxSizeMb;
  final int defaultHashMb;
  final int minHashMb;
  final int maxHashMb;
}

/// Built-in default: ALWAYS pinned first and used as automatic fallback.
const kMagicianDefaultEngine = OfficialEngineEntry(
  id: 'the-magician-v1.5.0',
  name: 'The Magician',
  version: '1.5.0',
  isBuiltIn: true,
  subtitle: 'Built-in · Offline · Zero NNUE',
  defaultHashMb: 16,
  minHashMb: 1,
  maxHashMb: 32,
);

/// Curated catalog of official public GitHub release entries.
/// Only HTTPS GitHub release URLs are permitted by [isAllowedOfficialUrl].
const kOfficialEngineCatalog = <OfficialEngineEntry>[
  kMagicianDefaultEngine,
  OfficialEngineEntry(
    id: 'stockfish-official-arm64',
    name: 'Stockfish',
    version: 'official',
    isBuiltIn: false,
    subtitle: 'Official GitHub Release · arm64-v8a',
    downloadUrl:
        'https://github.com/official-stockfish/Stockfish/releases/latest/download/stockfish-android-armv8.tar',
    approxSizeMb: 48,
    defaultHashMb: 16,
    minHashMb: 1,
    maxHashMb: 256,
  ),
];

/// Strictly allowlists HTTPS official GitHub release asset URLs only (zero mirrors/HTTP/tokens).
final _officialReleasePathRe = RegExp(r'^/[^/]+/[^/]+/releases/(download/|latest/download/)');

bool isAllowedOfficialUrl(String url) {
  final uri = Uri.tryParse(url);
  if (uri == null || uri.scheme != 'https' || uri.host != 'github.com') {
    return false;
  }
  if (uri.userInfo.isNotEmpty) {
    return false;
  }
  return _officialReleasePathRe.hasMatch(uri.path);
}

class DownloadProgress {
  const DownloadProgress({
    required this.receivedBytes,
    required this.totalBytes,
    required this.phase,
  });

  final int receivedBytes;
  final int totalBytes;
  final String phase;

  double? get fraction => totalBytes > 0 ? (receivedBytes / totalBytes).clamp(0.0, 1.0) : null;
}

class DownloadResult {
  const DownloadResult.success(this.filePath, {required this.sha256Verified})
      : error = null,
        fellBackToMagician = false;

  const DownloadResult.failure(this.error)
      : filePath = null,
        sha256Verified = false,
        fellBackToMagician = true;

  final String? filePath;
  final bool sha256Verified;
  final String? error;
  final bool fellBackToMagician;
}

/// Atomic one-click downloader for official public GitHub release engine assets.
///
/// - Rejects any non-official or non-HTTPS URL.
/// - Streams to a `.part` temp file and deletes it on cancel/error/SHA-256 mismatch.
/// - Reports `fellBackToMagician: true` on any failure so UI always keeps The Magician v1.5.0 active.
class OfficialEngineDownloader {
  OfficialEngineDownloader({HttpClient? client}) : _client = client ?? HttpClient();

  final HttpClient _client;
  bool _cancelled = false;

  void cancel() {
    _cancelled = true;
  }

  void dispose() {
    _cancelled = true;
    _client.close(force: true);
  }

  Future<DownloadResult> download({
    required OfficialEngineEntry entry,
    required Directory targetDir,
    void Function(DownloadProgress progress)? onProgress,
  }) async {
    _cancelled = false;
    final url = entry.downloadUrl;
    if (url == null || !isAllowedOfficialUrl(url)) {
      return const DownloadResult.failure(
        'Blocked non-official download URL. Using The Magician v1.5.0 as fallback.',
      );
    }

    await targetDir.create(recursive: true);
    final finalFile = File('${targetDir.path}/${entry.id}.bin');
    final tempFile = File('${targetDir.path}/${entry.id}.part');

    IOSink? sink;
    try {
      final request = await _client.getUrl(Uri.parse(url));
      final response = await request.close();
      if (response.statusCode < 200 || response.statusCode >= 300) {
        await response.drain<void>();
        return DownloadResult.failure(
          'Download failed (HTTP ${response.statusCode}). Using The Magician v1.5.0 as fallback.',
        );
      }

      final total = response.contentLength;
      var received = 0;
      sink = tempFile.openWrite();

      await for (final chunk in response) {
        if (_cancelled) {
          await sink.close();
          sink = null;
          if (await tempFile.exists()) await tempFile.delete();
          return const DownloadResult.failure(
            'Download cancelled. Using The Magician v1.5.0 as fallback.',
          );
        }
        sink.add(chunk);
        received += chunk.length;
        onProgress?.call(DownloadProgress(
          receivedBytes: received,
          totalBytes: total,
          phase: 'Downloading…',
        ));
      }

      await sink.flush();
      await sink.close();
      sink = null;

      // SHA-256 verification when a pinned digest is provided.
      var verified = false;
      final expected = entry.expectedSha256?.toLowerCase().trim();
      if (expected != null && expected.isNotEmpty) {
        onProgress?.call(DownloadProgress(
          receivedBytes: received,
          totalBytes: total,
          phase: 'Verifying SHA-256…',
        ));
        final digest = await sha256.bind(tempFile.openRead()).first;
        if (digest.toString().toLowerCase() != expected) {
          if (await tempFile.exists()) await tempFile.delete();
          return const DownloadResult.failure(
            'SHA-256 mismatch. File discarded. Using The Magician v1.5.0 as fallback.',
          );
        }
        verified = true;
      }

      // Atomic replace on Android/POSIX within the same directory.
      await tempFile.rename(finalFile.path);
      return DownloadResult.success(finalFile.path, sha256Verified: verified);
    } catch (e) {
      try {
        await sink?.close();
      } catch (_) {}
      if (await tempFile.exists()) {
        await tempFile.delete();
      }
      return DownloadResult.failure(
        'Download error ($e). Using The Magician v1.5.0 as fallback.',
      );
    }
  }
}
