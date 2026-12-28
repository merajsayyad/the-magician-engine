import 'dart:io';
import 'dart:typed_data';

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
    this.availabilityNote,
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

  /// Shown when no official prebuilt Android arm64 binary is published on GitHub Releases.
  final String? availabilityNote;

  bool get isDownloadable => !isBuiltIn && downloadUrl != null;
  bool get isSourceOnly => !isBuiltIn && downloadUrl == null;
}

/// Built-in default: Stockfish 19 (sf_19) paired with the Magician MultiPV Harness.
const kStockfish19DefaultEngine = OfficialEngineEntry(
  id: 'stockfish-19-sf19',
  name: 'Stockfish 19',
  version: 'sf_19',
  isBuiltIn: true,
  subtitle: 'Official 2026 Release · MultiPV 5-10 Magician Harness · Mobile Capped',
  defaultHashMb: 16,
  minHashMb: 1,
  maxHashMb: 64,
);

/// Built-in default alias pointing to [kStockfish19DefaultEngine].
const kMagicianDefaultEngine = kStockfish19DefaultEngine;

/// Classic zero-NNUE offline C++20 engine fallback.
const kMagicianClassicEngine = OfficialEngineEntry(
  id: 'the-magician-v2.0.1',
  name: 'The Magician (Classic)',
  version: '2.0.1',
  isBuiltIn: true,
  subtitle: 'Built-in · Classic C++20 · Offline · Zero NNUE',
  defaultHashMb: 16,
  minHashMb: 1,
  maxHashMb: 32,
);

/// Built-in upstream engines already packaged inside lichess-org/mobile.
const kBuiltinLc0Engine = OfficialEngineEntry(
  id: 'lc0-builtin',
  name: 'Leela Chess Zero (Lc0)',
  version: 'built-in',
  isBuiltIn: true,
  subtitle: 'Built-in Neural Engine · Warning: requires large weights & heavy GPU/CPU backend',
  defaultHashMb: 16,
  minHashMb: 1,
  maxHashMb: 128,
);

const kBuiltinStockfishLightEngine = OfficialEngineEntry(
  id: 'stockfish-light-builtin',
  name: 'Stockfish 19 (Light)',
  version: 'built-in',
  isBuiltIn: true,
  subtitle: 'Built-in · Fast 1MB NNUE · Ready instantly',
  defaultHashMb: 16,
  minHashMb: 1,
  maxHashMb: 128,
);

/// Curated catalog of built-in engines and official public GitHub release entries.
/// Only HTTPS GitHub release URLs are permitted by [isAllowedOfficialUrl].
const kOfficialEngineCatalog = <OfficialEngineEntry>[
  kStockfish19DefaultEngine,
  kMagicianClassicEngine,
  kBuiltinLc0Engine,
  kBuiltinStockfishLightEngine,
  OfficialEngineEntry(
    id: 'stockfish-official-arm64',
    name: 'Stockfish',
    version: 'sf_19',
    isBuiltIn: false,
    subtitle: 'Official GitHub Release (sf_19) · arm64-v8a Universal',
    downloadUrl:
        'https://github.com/official-stockfish/Stockfish/releases/download/sf_19/stockfish-android-arm64-universal.tar.gz',
    expectedSha256:
        'ebb24051aa4a222b4daaf049b882ecf1163d370c128fe02316602643f4d5e426',
    approxSizeMb: 48,
    defaultHashMb: 16,
    minHashMb: 1,
    maxHashMb: 64,
  ),
  OfficialEngineEntry(
    id: 'rodent-iv-source',
    name: 'Rodent IV',
    version: 'source-only',
    isBuiltIn: false,
    subtitle: 'Official repo: nescitus/rodent-iv',
    availabilityNote: 'No official prebuilt Android arm64 binary on GitHub Releases (source only).',
  ),
  OfficialEngineEntry(
    id: 'opental-source',
    name: 'OpenTal',
    version: 'source-only',
    isBuiltIn: false,
    subtitle: 'Official repo: bcm314/OpenTal',
    availabilityNote: 'No official prebuilt Android arm64 binary on GitHub Releases (source only).',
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

/// Returns true if the URL path points to a `.tar` archive.
bool isTarArchiveUrl(String url) {
  final uri = Uri.tryParse(url);
  if (uri == null) return false;
  return uri.path.toLowerCase().endsWith('.tar');
}

/// Returns true if the URL path points to a `.tar.gz` or `.tgz` archive.
bool isTarGzArchiveUrl(String url) {
  final uri = Uri.tryParse(url);
  if (uri == null) return false;
  final path = uri.path.toLowerCase();
  return path.endsWith('.tar.gz') || path.endsWith('.tgz');
}

/// Stream-decompresses a gzip archive into [tarOutput] using `dart:io`.
Future<bool> _decompressGzipToFile(File gzFile, File tarOutput) async {
  final sink = tarOutput.openWrite();
  try {
    var totalBytes = 0;
    await for (final chunk in gzFile.openRead().transform(gzip.decoder)) {
      sink.add(chunk);
      totalBytes += chunk.length;
    }
    await sink.flush();
    return totalBytes > 0;
  } catch (_) {
    return false;
  } finally {
    await sink.close();
  }
}

int? _parseTarOctal(Uint8List header, int offset, int length) {
  final slice = header.sublist(offset, offset + length);
  final str = String.fromCharCodes(slice)
      .split('\x00')
      .first
      .trim();
  if (str.isEmpty) return 0;
  return int.tryParse(str, radix: 8);
}

String _readTarString(Uint8List header, int offset, int length) {
  final slice = header.sublist(offset, offset + length);
  final end = slice.indexOf(0);
  final valid = end == -1 ? slice : slice.sublist(0, end);
  return String.fromCharCodes(valid).trim();
}

bool _isSafeTarMemberName(String name) {
  if (name.isEmpty || name.startsWith('/') || name.startsWith('\\')) {
    return false;
  }
  final parts = name.split(RegExp(r'[/\\]'));
  return !parts.any((p) => p == '..');
}

bool _isSkippableAssetName(String name) {
  final lower = name.toLowerCase();
  return lower.endsWith('.txt') ||
      lower.endsWith('.md') ||
      lower.endsWith('.json') ||
      lower.endsWith('.sha256') ||
      lower.endsWith('.sig') ||
      lower.endsWith('.license') ||
      lower.endsWith('/copying') ||
      lower == 'copying' ||
      lower.endsWith('/authors') ||
      lower == 'authors';
}

/// Pure-Dart POSIX ustar `.tar` extractor (zero extra pub dependencies).
/// Finds the largest safe regular non-metadata file inside [tarFile], writes it
/// to [outputFile], and refuses path-traversal entries or empty results.
Future<bool> _extractExecutableFromTar(
  File tarFile,
  File outputFile, {
  String? preferredToken,
}) async {
  final raf = await tarFile.open(mode: FileMode.read);
  try {
    final fileLen = await raf.length();
    int? chosenOffset;
    int chosenSize = -1;
    bool chosenPreferred = false;

    final token = preferredToken?.toLowerCase();
    var offset = 0;
    while (offset + 512 <= fileLen) {
      await raf.setPosition(offset);
      final header = await raf.read(512);
      if (header.length < 512) break;

      // Two consecutive zero blocks mark end-of-archive.
      var allZero = true;
      for (final b in header) {
        if (b != 0) {
          allZero = false;
          break;
        }
      }
      if (allZero) break;

      final rawName = _readTarString(header, 0, 100);
      final prefix = _readTarString(header, 345, 155);
      final fullName = prefix.isNotEmpty ? '$prefix/$rawName' : rawName;
      final size = _parseTarOctal(header, 124, 12);
      final typeFlag = header[156];

      if (size == null || size < 0) {
        return false;
      }

      final dataOffset = offset + 512;
      final paddedSize = ((size + 511) ~/ 512) * 512;
      if (dataOffset + size > fileLen) {
        return false;
      }

      final isRegularFile = typeFlag == 0 || typeFlag == 48; // '\0' or '0'
      if (isRegularFile &&
          size > 0 &&
          _isSafeTarMemberName(fullName) &&
          !_isSkippableAssetName(fullName)) {
        final baseName = fullName.split('/').last.toLowerCase();
        final isPreferred = token != null && token.isNotEmpty && baseName.contains(token);
        if ((isPreferred && !chosenPreferred) ||
            (isPreferred == chosenPreferred && size > chosenSize)) {
          chosenOffset = dataOffset;
          chosenSize = size;
          chosenPreferred = isPreferred;
        }
      }

      offset = dataOffset + paddedSize;
    }

    if (chosenOffset == null || chosenSize <= 0) {
      return false;
    }

    await raf.setPosition(chosenOffset);
    final sink = outputFile.openWrite();
    try {
      var remaining = chosenSize;
      const chunkSize = 64 * 1024;
      while (remaining > 0) {
        final toRead = remaining < chunkSize ? remaining : chunkSize;
        final chunk = await raf.read(toRead);
        if (chunk.isEmpty) {
          return false;
        }
        sink.add(chunk);
        remaining -= chunk.length;
      }
      await sink.flush();
    } finally {
      await sink.close();
    }
    return true;
  } finally {
    await raf.close();
  }
}

Future<bool> _makeExecutable(File file) async {
  try {
    final res = await Process.run('chmod', ['0755', file.path]);
    return res.exitCode == 0;
  } catch (_) {
    return false;
  }
}

/// Atomic one-click downloader for official public GitHub release engine assets.
///
/// - Rejects any non-official or non-HTTPS URL.
/// - Streams to a `.part` temp file and deletes it on cancel/error/SHA-256 mismatch.
/// - Safely extracts `.tar` release archives and sets `chmod 0755` on the binary.
/// - Reports `fellBackToMagician: true` on any failure so UI always keeps The Magician v2.0.0 active.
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

  Future<void> _deleteIfExists(File file) async {
    try {
      if (await file.exists()) await file.delete();
    } catch (_) {}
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
        'Blocked non-official download URL. Using The Magician v2.0.0 as fallback.',
      );
    }

    await targetDir.create(recursive: true);
    final finalFile = File('${targetDir.path}/${entry.id}.bin');
    final tempFile = File('${targetDir.path}/${entry.id}.part');
    final extractedTemp = File('${targetDir.path}/${entry.id}.extract.part');

    IOSink? sink;
    try {
      final request = await _client.getUrl(Uri.parse(url));
      final response = await request.close();
      if (response.statusCode < 200 || response.statusCode >= 300) {
        await response.drain<void>();
        return DownloadResult.failure(
          'Download failed (HTTP ${response.statusCode}). Using The Magician v2.0.0 as fallback.',
        );
      }

      final total = response.contentLength;
      var received = 0;
      final out = tempFile.openWrite();
      sink = out;

      await for (final chunk in response) {
        if (_cancelled) {
          await out.close();
          sink = null;
          await _deleteIfExists(tempFile);
          return const DownloadResult.failure(
            'Download cancelled. Using The Magician v2.0.0 as fallback.',
          );
        }
        out.add(chunk);
        received += chunk.length;
        onProgress?.call(DownloadProgress(
          receivedBytes: received,
          totalBytes: total,
          phase: 'Downloading…',
        ));
      }

      await out.flush();
      await out.close();
      sink = null;

      if (received <= 0) {
        await _deleteIfExists(tempFile);
        return const DownloadResult.failure(
          'Downloaded file was empty. Using The Magician v2.0.0 as fallback.',
        );
      }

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
          await _deleteIfExists(tempFile);
          return const DownloadResult.failure(
            'SHA-256 mismatch. File discarded. Using The Magician v2.0.0 as fallback.',
          );
        }
        verified = true;
      }

      // Extract binary if the release asset is a `.tar.gz` / `.tgz` or `.tar` archive.
      File candidate = tempFile;
      if (isTarGzArchiveUrl(url)) {
        final tempTar = File('${targetDir.path}/${entry.id}.decomp.tar');
        var extracted = false;
        try {
          onProgress?.call(DownloadProgress(
            receivedBytes: received,
            totalBytes: total,
            phase: 'Decompressing archive…',
          ));
          final decompressed = await _decompressGzipToFile(tempFile, tempTar);
          await _deleteIfExists(tempFile);
          if (!decompressed) {
            return const DownloadResult.failure(
              'Archive decompression failed or produced empty output. Using fallback engine.',
            );
          }
          onProgress?.call(DownloadProgress(
            receivedBytes: received,
            totalBytes: total,
            phase: 'Extracting engine binary…',
          ));
          extracted = await _extractExecutableFromTar(
            tempTar,
            extractedTemp,
            preferredToken: entry.name,
          );
        } finally {
          await _deleteIfExists(tempTar);
        }
        if (!extracted) {
          await _deleteIfExists(extractedTemp);
          return const DownloadResult.failure(
            'Archive did not contain a valid engine binary. Using fallback engine.',
          );
        }
        candidate = extractedTemp;
      } else if (isTarArchiveUrl(url)) {
        onProgress?.call(DownloadProgress(
          receivedBytes: received,
          totalBytes: total,
          phase: 'Extracting engine binary…',
        ));
        final extracted = await _extractExecutableFromTar(
          tempFile,
          extractedTemp,
          preferredToken: entry.name,
        );
        await _deleteIfExists(tempFile);
        if (!extracted) {
          await _deleteIfExists(extractedTemp);
          return const DownloadResult.failure(
            'Archive did not contain a valid engine binary. Using fallback engine.',
          );
        }
        candidate = extractedTemp;
      }

      final chmodOk = await _makeExecutable(candidate);
      if (!chmodOk) {
        await _deleteIfExists(candidate);
        return const DownloadResult.failure(
          'Could not mark engine binary executable. Using The Magician v2.0.0 as fallback.',
        );
      }

      // Atomic replace on Android/POSIX within the same directory.
      await candidate.rename(finalFile.path);
      return DownloadResult.success(finalFile.path, sha256Verified: verified);
    } catch (e) {
      try {
        await sink?.close();
      } catch (_) {}
      await _deleteIfExists(tempFile);
      await _deleteIfExists(extractedTemp);
      return DownloadResult.failure(
        'Download error ($e). Using The Magician v2.0.0 as fallback.',
      );
    }
  }
}
