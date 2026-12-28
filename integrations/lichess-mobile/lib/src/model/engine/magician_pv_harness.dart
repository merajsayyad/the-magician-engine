import 'package:dartchess/dartchess.dart';
import 'package:fast_immutable_collections/fast_immutable_collections.dart';
import 'package:lichess_mobile/src/model/common/eval.dart';

/// Tactical/Tal re-ranking intensity for Stockfish 19 MultiPV candidate lines.
///
/// The Evaluation Bar ALWAYS uses [MagicianHarnessResult.rawBestPv] (unmodified
/// raw #1 from Stockfish) so engine evaluation integrity is never distorted.
enum MagicianMode {
  off,
  balanced,
  chaos,
  maxTal;

  String get label => switch (this) {
    MagicianMode.off => 'Off',
    MagicianMode.balanced => 'Balanced',
    MagicianMode.chaos => 'Chaos',
    MagicianMode.maxTal => 'Max Tal',
  };

  /// Maximum allowed centipawn drop below raw #1 before a line is flagged as a blunder.
  int get blunderFloorCp => switch (this) {
    MagicianMode.off => 0,
    MagicianMode.balanced => 35,
    MagicianMode.chaos => 80,
    MagicianMode.maxTal => 140,
  };

  /// Number of MultiPV lines requested from Stockfish to feed the harness pool.
  int get poolMultiPv => switch (this) {
    MagicianMode.off => 5,
    MagicianMode.balanced => 6,
    MagicianMode.chaos => 8,
    MagicianMode.maxTal => 10,
  };

  /// Maximum number of lines surfaced to the user after ranking.
  int get displayCount => 5;

  bool get isActive => this != MagicianMode.off;
}

/// Scored candidate PV produced by [MagicianPvHarness.rank].
class MagicianCandidate {
  const MagicianCandidate({
    required this.pv,
    required this.rawRank,
    required this.rawCp,
    required this.isMate,
    required this.magicianScore,
    required this.bonusCp,
    required this.withinBlunderFloor,
    required this.tags,
  });

  /// Original unmodified [PvData] line from Stockfish.
  final PvData pv;

  /// 1-based rank in the raw Stockfish MultiPV output.
  final int rawRank;

  /// Effective centipawns from the side-to-move perspective.
  /// Mate scores are mapped to `+(30000 - ply)` or `-(30000 - ply)`.
  final int rawCp;

  /// True when the raw score is a forced mate score.
  final bool isMate;

  /// Final ranking score (`rawCp + bonusCp` when active).
  final int magicianScore;

  /// Net tactical/Tal bonus (or anti-repetition penalty) in centipawns.
  final int bonusCp;

  /// True if the candidate stays within the active blunder floor relative to raw #1
  /// and does not throw an equal/winning position into a forced mate.
  final bool withinBlunderFloor;

  /// Descriptive tactical tags: `'check'`, `'sac'`, `'king-hunt'`, `'sharp'`,
  /// `'open-file'`, `'anti-draw'`.
  final List<String> tags;
}

/// Output of [MagicianPvHarness.rank].
class MagicianHarnessResult {
  const MagicianHarnessResult({
    required this.ranked,
    required this.displayPvs,
    required this.rawBestPv,
  });

  /// Top ranked candidates (length <= `maxDisplay`).
  final List<MagicianCandidate> ranked;

  /// Convenience projection of [ranked] to [PvData] lines for analysis widgets.
  final List<PvData> displayPvs;

  /// ALWAYS the unmodified raw #1 PV from Stockfish for Eval Bar integrity.
  final PvData? rawBestPv;
}

/// Pure-Dart deterministic MultiPV re-ranker that brings "The Magician"
/// (Mikhail Tal / aggressive attacking) move selection to Stockfish 19 output
/// under a strict blunder floor.
class MagicianPvHarness {
  const MagicianPvHarness();

  static const int _mateScoreBase = 30000;
  static const int _sacrificeDropThresholdCp = 100;
  static const int _maxInspectPlies = 4;

  /// Deterministically ranks [rawPvs] for [position] according to [mode].
  static MagicianHarnessResult rank({
    required Position position,
    required IList<PvData> rawPvs,
    required MagicianMode mode,
    int? blunderFloorOverrideCp,
    int maxDisplay = 5,
    Set<String> avoidRepetitionUcis = const {},
  }) {
    if (rawPvs.isEmpty || maxDisplay <= 0) {
      return const MagicianHarnessResult(
        ranked: <MagicianCandidate>[],
        displayPvs: <PvData>[],
        rawBestPv: null,
      );
    }

    final rawBestPv = rawPvs.first;
    final turn = position.turn;

    // Mode OFF: preserve exact raw Stockfish order untouched.
    if (!mode.isActive) {
      final limit = rawPvs.length < maxDisplay ? rawPvs.length : maxDisplay;
      final ranked = <MagicianCandidate>[
        for (var i = 0; i < limit; i++)
          _buildPassthroughCandidate(rawPvs[i], i + 1, turn),
      ];
      return MagicianHarnessResult(
        ranked: ranked,
        displayPvs: ranked.map((c) => c.pv).toList(growable: false),
        rawBestPv: rawBestPv,
      );
    }

    final effectiveFloorCp =
        (blunderFloorOverrideCp ?? mode.blunderFloorCp).clamp(0, 1000);
    final bestRawCp = _effectiveCp(rawBestPv, turn);
    final rootMaterial = _materialBalanceCp(position.board, turn);
    final enemyKing = position.board.kingOf(turn.opposite);
    final rootQueenCount = _countRole(position.board, Role.queen);
    final rootEnemyKingFileOpenness =
        enemyKing == null ? 0 : _openFileScoreNearKing(position.board, enemyKing);

    final candidates = <MagicianCandidate>[];
    for (var i = 0; i < rawPvs.length; i++) {
      final pv = rawPvs[i];
      final rawRank = i + 1;
      final rawCp = _effectiveCp(pv, turn);
      final isMate = pv.mate != null;

      final losesToForcedMate = isMate && rawCp < 0 && bestRawCp >= -50;
      final withinBlunderFloor = rawRank == 1 ||
          (!losesToForcedMate && (bestRawCp - rawCp <= effectiveFloorCp));

      final evalFeatures = _analyzePvLine(
        root: position,
        pv: pv,
        turn: turn,
        rootMaterial: rootMaterial,
        rootEnemyKingFileOpenness: rootEnemyKingFileOpenness,
        rootQueenCount: rootQueenCount,
        withinBlunderFloor: withinBlunderFloor,
        avoidRepetitionUcis: avoidRepetitionUcis,
        rawCp: rawCp,
      );

      final bonusCp = _computeBonusCp(
        mode: mode,
        features: evalFeatures,
      );

      candidates.add(
        MagicianCandidate(
          pv: pv,
          rawRank: rawRank,
          rawCp: rawCp,
          isMate: isMate,
          magicianScore: rawCp + bonusCp,
          bonusCp: bonusCp,
          withinBlunderFloor: withinBlunderFloor,
          tags: evalFeatures.tags,
        ),
      );
    }

    // Strict blunder floor: valid candidates ALWAYS rank above out-of-floor ones.
    candidates.sort((a, b) {
      if (a.withinBlunderFloor != b.withinBlunderFloor) {
        return a.withinBlunderFloor ? -1 : 1;
      }
      final scoreCmp = b.magicianScore.compareTo(a.magicianScore);
      if (scoreCmp != 0) return scoreCmp;
      final rawCmp = b.rawCp.compareTo(a.rawCp);
      if (rawCmp != 0) return rawCmp;
      return a.rawRank.compareTo(b.rawRank);
    });

    final capped = candidates.length > maxDisplay
        ? candidates.sublist(0, maxDisplay)
        : candidates;

    return MagicianHarnessResult(
      ranked: List<MagicianCandidate>.unmodifiable(capped),
      displayPvs: List<PvData>.unmodifiable(
        capped.map((c) => c.pv).toList(growable: false),
      ),
      rawBestPv: rawBestPv,
    );
  }

  static MagicianCandidate _buildPassthroughCandidate(
    PvData pv,
    int rawRank,
    Side turn,
  ) {
    final rawCp = _effectiveCp(pv, turn);
    return MagicianCandidate(
      pv: pv,
      rawRank: rawRank,
      rawCp: rawCp,
      isMate: pv.mate != null,
      magicianScore: rawCp,
      bonusCp: 0,
      withinBlunderFloor: true,
      tags: const <String>[],
    );
  }

  /// Converts [PvData] score (White perspective in Lichess Mobile) into
  /// side-to-move effective centipawns.
  static int _effectiveCp(PvData pv, Side turn) {
    final sign = turn == Side.white ? 1 : -1;
    if (pv.mate != null) {
      final m = pv.mate! * sign;
      if (m == 0) return 0;
      final ply = m.abs().clamp(0, 999);
      return m > 0 ? (_mateScoreBase - ply) : (-_mateScoreBase + ply);
    }
    return (pv.cp ?? 0) * sign;
  }

  static _PvFeatures _analyzePvLine({
    required Position root,
    required PvData pv,
    required Side turn,
    required int rootMaterial,
    required int rootEnemyKingFileOpenness,
    required int rootQueenCount,
    required bool withinBlunderFloor,
    required Set<String> avoidRepetitionUcis,
    required int rawCp,
  }) {
    var cur = root;
    var checks = 0;
    var forcingEvents = 0;
    var kingZonePressure = 0;
    var maxOpenFileGain = 0;
    var minMaterialDelta = 0;
    var tradedQueens = false;
    var firstMoveRepeated = false;
    var firstMoveToEnemyKingZone = false;
    var validPlies = 0;

    final maxPlies =
        pv.moves.length < _maxInspectPlies ? pv.moves.length : _maxInspectPlies;

    for (var ply = 0; ply < maxPlies; ply++) {
      final uci = pv.moves[ply];
      if (ply == 0 && avoidRepetitionUcis.contains(uci)) {
        firstMoveRepeated = true;
      }

      Move? move;
      try {
        move = Move.parse(uci);
      } catch (_) {
        break;
      }
      if (move == null || !cur.isLegal(move)) {
        break;
      }

      final movingSide = cur.turn;
      final movingPiece =
          move is NormalMove ? cur.board.pieceAt(move.from) : null;
      final targetPiece = cur.board.pieceAt(move.to);
      final isEnPassant = move is NormalMove &&
          movingPiece?.role == Role.pawn &&
          move.from.file.value != move.to.file.value &&
          targetPiece == null;
      final isCapture = targetPiece != null || isEnPassant;
      final isPromotion = move is NormalMove && move.promotion != null;

      if (movingSide == turn) {
        if (isCapture) forcingEvents++;
        if (isPromotion) forcingEvents += 2;
        if (ply == 0) {
          final enemyKing = cur.board.kingOf(turn.opposite);
          if (enemyKing != null && _chebyshevDist(move.to, enemyKing) <= 2) {
            firstMoveToEnemyKingZone = true;
            kingZonePressure += 2;
          }
        }
      }

      try {
        cur = cur.playUnchecked(move);
      } catch (_) {
        break;
      }
      validPlies++;

      if (cur.isCheck && movingSide == turn) {
        checks++;
      }

      final matDelta = _materialBalanceCp(cur.board, turn) - rootMaterial;
      if (matDelta < minMaterialDelta) {
        minMaterialDelta = matDelta;
      }

      final enemyKingAfter = cur.board.kingOf(turn.opposite);
      if (enemyKingAfter != null) {
        final openScore = _openFileScoreNearKing(cur.board, enemyKingAfter);
        final gain = openScore - rootEnemyKingFileOpenness;
        if (gain > maxOpenFileGain) {
          maxOpenFileGain = gain;
        }
        if (movingSide == turn) {
          kingZonePressure += _countKingZoneAttackers(
            cur.board,
            enemyKingAfter,
            turn,
          );
        }
      }
    }

    if (rootQueenCount >= 2 && _countRole(cur.board, Role.queen) < rootQueenCount) {
      tradedQueens = true;
    }

    // Verified sacrifice: material drops >= 100cp across first 2-4 plies
    // while Stockfish still approves the line within the blunder floor.
    final isVerifiedSac = withinBlunderFloor &&
        validPlies >= 1 &&
        minMaterialDelta <= -_sacrificeDropThresholdCp;

    final isAntiDraw = !firstMoveRepeated &&
        !tradedQueens &&
        rootQueenCount >= 2 &&
        rawCp.abs() <= 150 &&
        (forcingEvents > 0 || checks > 0 || kingZonePressure >= 2);

    final tags = <String>[];
    if (checks > 0) tags.add('check');
    if (isVerifiedSac) tags.add('sac');
    if (kingZonePressure >= 2 || firstMoveToEnemyKingZone) tags.add('king-hunt');
    if (forcingEvents >= 2) tags.add('sharp');
    if (maxOpenFileGain > 0) tags.add('open-file');
    if (isAntiDraw) tags.add('anti-draw');

    return _PvFeatures(
      checks: checks,
      forcingEvents: forcingEvents,
      kingZonePressure: kingZonePressure,
      openFileGain: maxOpenFileGain,
      isVerifiedSac: isVerifiedSac,
      firstMoveRepeated: firstMoveRepeated,
      isAntiDraw: isAntiDraw,
      tradedQueensInEqual: tradedQueens && rawCp.abs() <= 80,
      tags: List<String>.unmodifiable(tags),
    );
  }

  static int _computeBonusCp({
    required MagicianMode mode,
    required _PvFeatures features,
  }) {
    final (checkW, sacW, kingW, openFileW, sharpW, antiDrawW, repPenalty) =
        switch (mode) {
      MagicianMode.off => (0, 0, 0, 0, 0, 0, 0),
      MagicianMode.balanced => (10, 18, 4, 8, 5, 8, 25),
      MagicianMode.chaos => (18, 36, 7, 14, 9, 14, 45),
      MagicianMode.maxTal => (26, 55, 10, 20, 14, 20, 65),
    };

    var bonus = 0;
    bonus += features.checks.clamp(0, 3) * checkW;
    if (features.isVerifiedSac) bonus += sacW;
    bonus += features.kingZonePressure.clamp(0, 6) * kingW;
    bonus += features.openFileGain.clamp(0, 4) * openFileW;
    bonus += features.forcingEvents.clamp(0, 4) * sharpW;
    if (features.isAntiDraw) bonus += antiDrawW;
    if (features.firstMoveRepeated) bonus -= repPenalty;
    if (features.tradedQueensInEqual) bonus -= antiDrawW ~/ 2;
    return bonus;
  }

  static int _pieceValueCp(Role role) => switch (role) {
    Role.pawn => 100,
    Role.knight => 320,
    Role.bishop => 330,
    Role.rook => 500,
    Role.queen => 900,
    Role.king => 0,
  };

  static int _materialBalanceCp(Board board, Side pov) {
    var score = 0;
    for (final sq in Square.values) {
      final piece = board.pieceAt(sq);
      if (piece == null) continue;
      final val = _pieceValueCp(piece.role);
      score += piece.color == pov ? val : -val;
    }
    return score;
  }

  static int _countRole(Board board, Role role) {
    var count = 0;
    for (final sq in Square.values) {
      final piece = board.pieceAt(sq);
      if (piece != null && piece.role == role) count++;
    }
    return count;
  }

  static int _chebyshevDist(Square a, Square b) {
    final df = (a.file.value - b.file.value).abs();
    final dr = (a.rank.value - b.rank.value).abs();
    return df > dr ? df : dr;
  }

  /// Measures how open the files around [enemyKing] are (missing enemy/friendly
  /// pawns on the king file and its two adjacent files).
  static int _openFileScoreNearKing(Board board, Square enemyKing) {
    final kf = enemyKing.file.value;
    var score = 0;
    for (var f = kf - 1; f <= kf + 1; f++) {
      if (f < 0 || f > 7) continue;
      var pawnCount = 0;
      var heavyCount = 0;
      for (var r = 0; r < 8; r++) {
        final sq = Square.fromCoords(File(f), Rank(r));
        final piece = board.pieceAt(sq);
        if (piece == null) continue;
        if (piece.role == Role.pawn) pawnCount++;
        if (piece.role == Role.rook || piece.role == Role.queen) {
          heavyCount++;
        }
      }
      if (pawnCount == 0) {
        score += 1 + (heavyCount > 0 ? 1 : 0);
      } else if (pawnCount == 1 && heavyCount > 0) {
        score += 1;
      }
    }
    return score;
  }

  /// Counts distinct pieces of [attacker] directly pressuring the 3x3 ring
  /// around [enemyKing] (lightweight ray/step approximation).
  static int _countKingZoneAttackers(
    Board board,
    Square enemyKing,
    Side attacker,
  ) {
    final kf = enemyKing.file.value;
    final kr = enemyKing.rank.value;
    var pressure = 0;

    for (final sq in Square.values) {
      final piece = board.pieceAt(sq);
      if (piece == null || piece.color != attacker) continue;
      final pf = sq.file.value;
      final pr = sq.rank.value;
      final df = (pf - kf).abs();
      final dr = (pr - kr).abs();
      final dist = df > dr ? df : dr;

      switch (piece.role) {
        case Role.knight:
          if (dist <= 3) pressure++;
        case Role.queen:
          if (dist <= 3 || pf == kf || pr == kr || df == dr) pressure++;
        case Role.rook:
          if ((pf - kf).abs() <= 1 || pr == kr) pressure++;
        case Role.bishop:
          if (dist <= 4 && (df - dr).abs() <= 1) pressure++;
        case Role.pawn:
          if (dist <= 2) pressure++;
        case Role.king:
          break;
      }
    }
    return pressure;
  }
}

class _PvFeatures {
  const _PvFeatures({
    required this.checks,
    required this.forcingEvents,
    required this.kingZonePressure,
    required this.openFileGain,
    required this.isVerifiedSac,
    required this.firstMoveRepeated,
    required this.isAntiDraw,
    required this.tradedQueensInEqual,
    required this.tags,
  });

  final int checks;
  final int forcingEvents;
  final int kingZonePressure;
  final int openFileGain;
  final bool isVerifiedSac;
  final bool firstMoveRepeated;
  final bool isAntiDraw;
  final bool tradedQueensInEqual;
  final List<String> tags;
}
