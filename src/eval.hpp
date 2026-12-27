#pragma once

#include "bitboard.hpp"
#include "position.hpp"
#include "types.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

namespace magician {

// Tapered evaluation score pair (middlegame, endgame).
struct TaperedScore {
    Score mg = 0;
    Score eg = 0;

    constexpr TaperedScore operator+(TaperedScore rhs) const noexcept {
        return TaperedScore{mg + rhs.mg, eg + rhs.eg};
    }

    constexpr TaperedScore operator-(TaperedScore rhs) const noexcept {
        return TaperedScore{mg - rhs.mg, eg - rhs.eg};
    }

    constexpr TaperedScore& operator+=(TaperedScore rhs) noexcept {
        mg += rhs.mg;
        eg += rhs.eg;
        return *this;
    }

    constexpr TaperedScore& operator-=(TaperedScore rhs) noexcept {
        mg -= rhs.mg;
        eg -= rhs.eg;
        return *this;
    }
};

inline constexpr int kMaxPhase = 24;
inline constexpr std::array<int, kPieceTypeCount> kPhaseWeight = {
    0, // Pawn
    1, // Knight
    1, // Bishop
    2, // Rook
    4, // Queen
    0  // King
};

// Original piece base values (MG, EG) — classic centipawn scale.
inline constexpr std::array<TaperedScore, kPieceTypeCount> kMaterialValue = {{
    { 100, 110 }, // Pawn
    { 320, 305 }, // Knight
    { 335, 330 }, // Bishop
    { 500, 520 }, // Rook
    { 910, 940 }, // Queen
    {   0,   0 }  // King
}};

// King-zone attack unit weights by piece type.
inline constexpr std::array<int, kPieceTypeCount> kAttackWeight = {
    0, // Pawn
    2, // Knight
    2, // Bishop
    3, // Rook
    5, // Queen
    0  // King
};

// Mobility weights (per safe/active target square) for N, B, R, Q.
inline constexpr std::array<TaperedScore, kPieceTypeCount> kMobilityWeight = {{
    { 0, 0 }, // Pawn
    { 4, 4 }, // Knight
    { 4, 4 }, // Bishop
    { 2, 3 }, // Rook
    { 1, 2 }, // Queen
    { 0, 0 }  // King
}};

inline constexpr TaperedScore kRookOpenFile     = { 22, 10 };
inline constexpr TaperedScore kRookSemiOpenFile = { 12,  6 };
inline constexpr TaperedScore kTempoBonus       = { 10,  6 };

inline constexpr int kShieldAdvancedPenalty = 10;
inline constexpr int kShieldMissingPenalty  = 22;
inline constexpr int kMaxKingAttackBonusMg  = 260;
inline constexpr int kMaxInitiativeBonusMg  = 56;

// v2.0 passed-pawn steep scaling by relative rank (0..7 from owner's side).
// Index 4 = defender's 4th rank, 5 = defender's 3rd rank, 6 = defender's 2nd rank.
inline constexpr std::array<Score, 8> kPassedPawnMg = { 0,  6, 12, 22, 38,  66, 110, 0 };
inline constexpr std::array<Score, 8> kPassedPawnEg = { 0, 12, 22, 42, 74, 132, 220, 0 };

inline constexpr Score kEvalClamp = kScoreMate - kMaxPly - 1;

// Original Piece-Square Tables laid out visually from rank 8 (index 0..7)
// down to rank 1 (index 56..63). White indexes with (sq ^ 56); Black with sq.
inline constexpr std::array<std::array<Score, kSquareCount>, kPieceTypeCount> kPstMg = {{
    // Pawn (MG): encourage central control and sensible advancement.
    {{
         0,   0,   0,   0,   0,   0,   0,   0,
        35,  35,  38,  45,  45,  38,  35,  35,
        14,  18,  22,  30,  30,  22,  18,  14,
         6,   8,  14,  24,  24,  14,   8,   6,
         2,   4,  10,  20,  20,  10,   4,   2,
         2,  -2,  -2,   4,   4,  -2,  -2,   2,
         4,   8,   8, -14, -14,   8,   8,   4,
         0,   0,   0,   0,   0,   0,   0,   0
    }},
    // Knight (MG): strong centralization, rim penalty.
    {{
       -36, -24, -18, -14, -14, -18, -24, -36,
       -24, -10,   2,   8,   8,   2, -10, -24,
       -16,   4,  14,  18,  18,  14,   4, -16,
       -14,   8,  18,  22,  22,  18,   8, -14,
       -14,   6,  16,  20,  20,  16,   6, -14,
       -18,   2,  12,  14,  14,  12,   2, -18,
       -26, -12,   0,   4,   4,   0, -12, -26,
       -38, -26, -20, -16, -16, -20, -26, -38
    }},
    // Bishop (MG): active diagonals and fianchetto support.
    {{
       -18, -10, -10, -10, -10, -10, -10, -18,
       -10,   4,   2,   2,   2,   2,   4, -10,
       -10,   6,  10,  12,  12,  10,   6, -10,
        -8,   4,  10,  14,  14,  10,   4,  -8,
        -8,   8,   8,  14,  14,   8,   8,  -8,
        -8,   6,   8,  10,  10,   8,   6,  -8,
       -10,  10,   2,   2,   2,   2,  10, -10,
       -18, -10, -12, -10, -10, -12, -10, -18
    }},
    // Rook (MG): 7th rank invasion and central back-rank files.
    {{
         4,   6,   8,  10,  10,   8,   6,   4,
        14,  18,  20,  22,  22,  20,  18,  14,
        -2,   0,   2,   4,   4,   2,   0,  -2,
        -4,   0,   0,   2,   2,   0,   0,  -4,
        -4,   0,   0,   2,   2,   0,   0,  -4,
        -4,   0,   0,   2,   2,   0,   0,  -4,
        -4,   0,   0,   2,   2,   0,   0,  -4,
         0,   0,   4,   8,   8,   4,   0,   0
    }},
    // Queen (MG): modest centralization without rewarding premature outings.
    {{
       -16,  -8,  -6,  -4,  -4,  -6,  -8, -16,
        -8,   2,   4,   4,   4,   4,   2,  -8,
        -6,   4,   6,   6,   6,   6,   4,  -6,
        -4,   2,   4,   6,   6,   4,   2,  -4,
        -4,   2,   4,   6,   6,   4,   2,  -4,
        -6,   4,   4,   4,   4,   4,   4,  -6,
        -8,   0,   2,   2,   2,   2,   0,  -8,
       -16,  -8,  -6,  -2,  -2,  -6,  -8, -16
    }},
    // King (MG): favor castled shelter on the back rank.
    {{
       -32, -40, -40, -48, -48, -40, -40, -32,
       -32, -40, -40, -48, -48, -40, -40, -32,
       -28, -36, -36, -44, -44, -36, -36, -28,
       -24, -32, -32, -40, -40, -32, -32, -24,
       -18, -24, -24, -30, -30, -24, -24, -18,
       -10, -14, -14, -18, -18, -14, -14, -10,
        12,  14,   4,  -4,  -4,   4,  14,  12,
        18,  26,  10,  -4,  -4,  10,  26,  18
    }}
}};

inline constexpr std::array<std::array<Score, kSquareCount>, kPieceTypeCount> kPstEg = {{
    // Pawn (EG): strongly reward passed/advanced pawns.
    {{
         0,   0,   0,   0,   0,   0,   0,   0,
        62,  64,  66,  70,  70,  66,  64,  62,
        40,  42,  44,  48,  48,  44,  42,  40,
        24,  24,  26,  30,  30,  26,  24,  24,
        10,  10,  12,  16,  16,  12,  10,  10,
         2,   2,   4,   6,   6,   4,   2,   2,
        -2,  -2,   0,   0,   0,   0,  -2,  -2,
         0,   0,   0,   0,   0,   0,   0,   0
    }},
    // Knight (EG): centralization still matters.
    {{
       -32, -20, -14, -10, -10, -14, -20, -32,
       -20,  -6,   4,  10,  10,   4,  -6, -20,
       -14,   4,  14,  18,  18,  14,   4, -14,
       -10,   8,  18,  22,  22,  18,   8, -10,
       -10,   8,  18,  22,  22,  18,   8, -10,
       -14,   4,  14,  18,  18,  14,   4, -14,
       -20,  -6,   4,  10,  10,   4,  -6, -20,
       -32, -20, -14, -10, -10, -14, -20, -32
    }},
    // Bishop (EG): active across both wings.
    {{
       -14,  -8,  -6,  -4,  -4,  -6,  -8, -14,
        -8,   2,   6,   8,   8,   6,   2,  -8,
        -6,   6,  10,  12,  12,  10,   6,  -6,
        -4,   8,  12,  14,  14,  12,   8,  -4,
        -4,   8,  12,  14,  14,  12,   8,  -4,
        -6,   6,  10,  12,  12,  10,   6,  -6,
        -8,   2,   6,   8,   8,   6,   2,  -8,
       -14,  -8,  -6,  -4,  -4,  -6,  -8, -14
    }},
    // Rook (EG): push to active files and 7th rank.
    {{
         6,   8,  10,  12,  12,  10,   8,   6,
        14,  16,  18,  20,  20,  18,  16,  14,
         2,   4,   6,   8,   8,   6,   4,   2,
         0,   2,   4,   6,   6,   4,   2,   0,
         0,   2,   4,   6,   6,   4,   2,   0,
        -2,   0,   2,   4,   4,   2,   0,  -2,
        -4,  -2,   0,   2,   2,   0,  -2,  -4,
        -4,  -2,   0,   2,   2,   0,  -2,  -4
    }},
    // Queen (EG): central activity.
    {{
       -16,  -8,  -6,  -4,  -4,  -6,  -8, -16,
        -8,   2,   6,   8,   8,   6,   2,  -8,
        -6,   6,  10,  12,  12,  10,   6,  -6,
        -4,   8,  12,  16,  16,  12,   8,  -4,
        -4,   8,  12,  16,  16,  12,   8,  -4,
        -6,   6,  10,  12,  12,  10,   6,  -6,
        -8,   2,   6,   8,   8,   6,   2,  -8,
       -16,  -8,  -6,  -4,  -4,  -6,  -8, -16
    }},
    // King (EG): centralize actively.
    {{
       -34, -22, -14, -10, -10, -14, -22, -34,
       -22,  -6,   6,  12,  12,   6,  -6, -22,
       -14,   6,  18,  24,  24,  18,   6, -14,
       -10,  12,  24,  30,  30,  24,  12, -10,
       -10,  12,  24,  30,  30,  24,  12, -10,
       -14,   6,  18,  24,  24,  18,   6, -14,
       -22,  -6,   6,  12,  12,   6,  -6, -22,
       -34, -22, -14, -10, -10, -14, -22, -34
    }}
}};

namespace detail {

constexpr int pst_index(Color c, Square s) noexcept {
    const int idx = sq_index(s);
    return (c == Color::White) ? (idx ^ 56) : idx;
}

inline Bitboard enemy_pawn_attacks(const Position& pos, Color enemy) noexcept {
    const Bitboard pawns = pos.pieces(enemy, PieceType::Pawn);
    if (enemy == Color::White) {
        return ((pawns << 7) & kNotFileH) | ((pawns << 9) & kNotFileA);
    }
    return ((pawns >> 9) & kNotFileH) | ((pawns >> 7) & kNotFileA);
}

inline Bitboard king_zone_bb(Square ksq) noexcept {
    return (ksq == Square::None) ? 0ULL : (king_attacks(ksq) | square_bb(ksq));
}

inline int evaluate_pawn_shield(const Position& pos, Color c) noexcept {
    const Square ksq = pos.king_square(c);
    if (ksq == Square::None) {
        return 0;
    }

    const int kr = rank_of(ksq);
    // Only score pawn shield while king sits near its back two ranks.
    if (c == Color::White ? (kr > 1) : (kr < 6)) {
        return 0;
    }

    const int kf = file_of(ksq);
    const int f_lo = std::max(0, kf - 1);
    const int f_hi = std::min(7, kf + 1);
    const int dir = (c == Color::White) ? 1 : -1;
    const Bitboard my_pawns = pos.pieces(c, PieceType::Pawn);

    int penalty = 0;
    for (int f = f_lo; f <= f_hi; ++f) {
        const int r1 = kr + dir;
        const int r2 = kr + 2 * dir;
        const bool pawn_r1 = (r1 >= 0 && r1 < 8) && (my_pawns & square_bb(make_square(f, r1)));
        const bool pawn_r2 = (r2 >= 0 && r2 < 8) && (my_pawns & square_bb(make_square(f, r2)));
        if (pawn_r1) {
            continue;
        }
        if (pawn_r2) {
            penalty += kShieldAdvancedPenalty;
        } else {
            penalty += kShieldMissingPenalty;
        }
    }

    return -penalty;
}

inline Bitboard passed_pawn_mask(Color c, Square s) noexcept {
    const int f = file_of(s);
    const int r = rank_of(s);
    Bitboard mask = 0ULL;
    const int f_lo = std::max(0, f - 1);
    const int f_hi = std::min(7, f + 1);
    if (c == Color::White) {
        for (int nr = r + 1; nr < 8; ++nr) {
            for (int nf = f_lo; nf <= f_hi; ++nf) {
                mask |= square_bb(make_square(nf, nr));
            }
        }
    } else {
        for (int nr = r - 1; nr >= 0; --nr) {
            for (int nf = f_lo; nf <= f_hi; ++nf) {
                mask |= square_bb(make_square(nf, nr));
            }
        }
    }
    return mask;
}

inline int evaluate_back_rank_and_luft(const Position& pos, Color c, bool legacy_defense = false) noexcept {
    const Square ksq = pos.king_square(c);
    if (ksq == Square::None) {
        return 0;
    }

    const int kr = rank_of(ksq);
    const int back_rank = (c == Color::White) ? 0 : 7;
    if (kr != back_rank) {
        return 0;
    }

    const Color them = ~c;
    const Bitboard enemy_rq = pos.pieces(them, PieceType::Rook) | pos.pieces(them, PieceType::Queen);
    if (enemy_rq == 0ULL) {
        return 0;
    }

    const int kf = file_of(ksq);
    const int f_lo = std::max(0, kf - 1);
    const int f_hi = std::min(7, kf + 1);
    const int shield_rank = (c == Color::White) ? 1 : 6;
    const Bitboard my_pawns = pos.pieces(c, PieceType::Pawn);

    // King is boxed if all 3 adjacent shield squares (or 2 on a/h file) have our pawns.
    bool has_luft = false;
    int shield_pawns = 0;
    for (int f = f_lo; f <= f_hi; ++f) {
        const Square sq = make_square(f, shield_rank);
        if (my_pawns & square_bb(sq)) {
            ++shield_pawns;
        } else if ((pos.occupancy() & square_bb(sq)) == 0ULL) {
            has_luft = true;
        }
    }

    if (has_luft || shield_pawns < (f_hi - f_lo + 1)) {
        return 0;
    }

    const int heavy_count = popcount(enemy_rq);
    const Bitboard back_rank_bb = kRankMask[sq_index(ksq)];
    const Bitboard second_rank_bb = (c == Color::White) ? kRankMask[sq_index(Square::A2)]
                                                        : kRankMask[sq_index(Square::A7)];
    const bool enemy_on_back = (enemy_rq & back_rank_bb) != 0ULL;
    const bool enemy_on_second = (enemy_rq & second_rank_bb) != 0ULL;

    // Non-linear penalty: gentle when back rank is defended and unpressured,
    // steep when boxed against R/Q batteries or 2nd/7th/back-rank pressure.
    const Bitboard my_rq = pos.pieces(c, PieceType::Rook) | pos.pieces(c, PieceType::Queen);
    const bool has_back_defender = (my_rq & back_rank_bb) != 0ULL;
    const bool under_pressure = enemy_on_second || enemy_on_back || !has_back_defender;

    int penalty = 0;
    if (legacy_defense) {
        // v2.0.0 rollback profile (harsher defensive penalty).
        penalty = under_pressure ? 10 : 4;
        if (heavy_count >= 2 && under_pressure) {
            penalty += 14;
        }
        if (enemy_on_second) {
            penalty += 16;
        }
        if (enemy_on_back) {
            penalty += 22;
        }
        if (!has_back_defender) {
            penalty += (heavy_count >= 2 ? 18 : 10);
        }
    } else {
        // v2.0.1 restored Magician profile: only penalize meaningfully under active threat.
        penalty = under_pressure ? 4 : 0;
        if (heavy_count >= 2 && under_pressure) {
            penalty += 8;
        }
        if (enemy_on_second) {
            penalty += 10;
        }
        if (enemy_on_back) {
            penalty += 14;
        }
        if (!has_back_defender && (enemy_on_second || enemy_on_back)) {
            penalty += (heavy_count >= 2 ? 10 : 6);
        }
    }

    return -penalty;
}

struct SideEval {
    TaperedScore score{};
    int raw_material_mg = 0;
    int king_attackers = 0;
    int king_attack_units = 0;
    int passed_count = 0;
    int connected_or_protected_passers = 0;
    int minor_count = 0;
    int isolated_pawns = 0;
    bool rook_on_seventh = false;
    bool has_flank_weakness = false;
};

inline SideEval evaluate_side(const Position& pos, Color c, bool legacy_defense = false) noexcept {
    const Color them = ~c;
    const Bitboard us_occ = pos.occupancy(c);
    const Bitboard all_occ = pos.occupancy();
    const Bitboard my_pawns = pos.pieces(c, PieceType::Pawn);
    const Bitboard their_pawns = pos.pieces(them, PieceType::Pawn);
    const Bitboard safe_mask = ~us_occ & ~enemy_pawn_attacks(pos, them);
    const Bitboard target_ring = king_zone_bb(pos.king_square(them));
    const Square my_king = pos.king_square(c);
    const Square enemy_king = pos.king_square(them);
    const Bitboard my_rooks = pos.pieces(c, PieceType::Rook);
    const int dir = (c == Color::White) ? 1 : -1;

    SideEval out{};
    out.minor_count = popcount(pos.pieces(c, PieceType::Knight) | pos.pieces(c, PieceType::Bishop));

    int qside_iso = 0;
    int kside_iso = 0;

    for (int pt = 0; pt < kPieceTypeCount; ++pt) {
        const auto type = static_cast<PieceType>(pt);
        Bitboard bb = pos.pieces(c, type);
        while (bb) {
            const Square s = pop_lsb(bb);
            const int pidx = pst_index(c, s);

            out.raw_material_mg += kMaterialValue[pt].mg;
            out.score.mg += kMaterialValue[pt].mg + kPstMg[pt][pidx];
            out.score.eg += kMaterialValue[pt].eg + kPstEg[pt][pidx];

            if (type == PieceType::Pawn) {
                const int f = file_of(s);
                const int r = rank_of(s);
                const int rel_r = (c == Color::White) ? r : (7 - r);

                // Isolated pawn tracking (for two-weakness conversion).
                Bitboard adj_files = 0ULL;
                if (f > 0) adj_files |= kFileMask[f - 1];
                if (f < 7) adj_files |= kFileMask[f + 1];
                if ((my_pawns & adj_files) == 0ULL) {
                    ++out.isolated_pawns;
                    if (f <= 2) ++qside_iso;
                    else if (f >= 5) ++kside_iso;
                }

                // Passed pawn evaluation: steep scaling on defender's ranks 4 -> 3 -> 2.
                if ((their_pawns & passed_pawn_mask(c, s)) == 0ULL) {
                    ++out.passed_count;
                    Score pp_mg = kPassedPawnMg[rel_r];
                    Score pp_eg = kPassedPawnEg[rel_r];

                    // Connected or protected passed pawn.
                    const bool is_protected = (pawn_attacks(them, s) & my_pawns) != 0ULL;
                    const bool is_connected = (my_pawns & adj_files & kRankMask[sq_index(s)]) != 0ULL;
                    if (is_protected || is_connected) {
                        ++out.connected_or_protected_passers;
                        pp_mg += is_protected ? 20 : 14;
                        pp_eg += is_protected ? 34 : 24;
                    }

                    // Friendly rook behind the passed pawn.
                    const Bitboard same_file = kFileMask[f];
                    Bitboard behind_mask = 0ULL;
                    if (c == Color::White) {
                        for (int nr = r - 1; nr >= 0; --nr) {
                            behind_mask |= square_bb(make_square(f, nr));
                        }
                    } else {
                        for (int nr = r + 1; nr < 8; ++nr) {
                            behind_mask |= square_bb(make_square(f, nr));
                        }
                    }
                    if (my_rooks & same_file & behind_mask) {
                        if (rel_r >= 4) {
                            pp_mg += 14 + (rel_r - 4) * 6;
                            pp_eg += 26 + (rel_r - 4) * 12;
                        } else {
                            pp_mg += 8;
                            pp_eg += 14;
                        }
                    }

                    // Enemy king blockade check (stop square and proximity).
                    if (rel_r >= 4 && enemy_king != Square::None) {
                        const int stop_r = r + dir;
                        if (stop_r >= 0 && stop_r < 8) {
                            const int ek_dist = std::max(
                                std::abs(file_of(enemy_king) - f),
                                std::abs(rank_of(enemy_king) - stop_r)
                            );
                            if (ek_dist >= 2) {
                                pp_mg += (rel_r == 6) ? 28 : (rel_r == 5 ? 16 : 8);
                                pp_eg += (rel_r == 6) ? 58 : (rel_r == 5 ? 34 : 18);
                            } else if (ek_dist == 1) {
                                pp_mg += (rel_r == 6) ? 10 : 4;
                                pp_eg += (rel_r == 6) ? 22 : 10;
                            }
                        }
                    }

                    out.score.mg += pp_mg;
                    out.score.eg += pp_eg;
                }
                continue;
            }

            Bitboard atk = 0;
            if (type == PieceType::Knight) {
                atk = knight_attacks(s);
            } else if (type == PieceType::Bishop) {
                atk = bishop_attacks(s, all_occ);
            } else if (type == PieceType::Rook) {
                atk = rook_attacks(s, all_occ);
                const Bitboard file_mask = kFileMask[sq_index(s)];
                if ((my_pawns & file_mask) == 0ULL) {
                    out.score += ((their_pawns & file_mask) == 0ULL)
                        ? kRookOpenFile
                        : kRookSemiOpenFile;
                }
                const int rel_r = (c == Color::White) ? rank_of(s) : (7 - rank_of(s));
                if (rel_r == 6) {
                    out.rook_on_seventh = true;
                }
            } else if (type == PieceType::Queen) {
                atk = queen_attacks(s, all_occ);
            } else {
                continue;
            }

            const int mob = popcount(atk & safe_mask);
            out.score.mg += static_cast<Score>(mob) * kMobilityWeight[pt].mg;
            out.score.eg += static_cast<Score>(mob) * kMobilityWeight[pt].eg;

            if (target_ring && (atk & target_ring)) {
                ++out.king_attackers;
                out.king_attack_units += kAttackWeight[pt];
            }
        }
    }

    out.has_flank_weakness = (qside_iso > 0 && kside_iso > 0) || out.isolated_pawns >= 2;

    // Rook + king coordination bonus (active rook + centralized/advanced king).
    if (my_rooks && my_king != Square::None) {
        const int king_rel_r = (c == Color::White) ? rank_of(my_king) : (7 - rank_of(my_king));
        if (out.rook_on_seventh && king_rel_r >= 2) {
            out.score.eg += 16 + std::min(king_rel_r - 2, 3) * 4;
            out.score.mg += 6;
        }
    }

    // Pawn shield and non-linear back-rank/luft penalty apply mainly in the middlegame.
    out.score.mg += static_cast<Score>(evaluate_pawn_shield(pos, c));
    const int luft_pen = evaluate_back_rank_and_luft(pos, c, legacy_defense);
    out.score.mg += static_cast<Score>(luft_pen);
    out.score.eg += static_cast<Score>(luft_pen / 2);

    return out;
}

inline TaperedScore king_attack_bonus(const SideEval& se) noexcept {
    if (se.king_attackers <= 0 || se.king_attack_units <= 0) {
        return TaperedScore{0, 0};
    }
    const int raw_mg = se.king_attackers * se.king_attack_units * 3;
    const Score mg = static_cast<Score>(std::min(raw_mg, kMaxKingAttackBonusMg));
    const Score eg = mg / 4;
    return TaperedScore{mg, eg};
}

} // namespace detail

inline int compute_phase(const Position& pos) noexcept {
    int phase = 0;
    for (int pt = 1; pt < kPieceTypeCount - 1; ++pt) {
        const auto type = static_cast<PieceType>(pt);
        phase += (popcount(pos.pieces(Color::White, type)) +
                  popcount(pos.pieces(Color::Black, type))) * kPhaseWeight[pt];
    }
    return std::clamp(phase, 0, kMaxPhase);
}

inline Score evaluate(const Position& pos,
                      int chaos = kDefaultChaos,
                      bool legacy_defense = false,
                      bool verified_sacrifice = true,
                      bool tactical_verified = false) noexcept {
    const Color us = pos.side_to_move();
    const Color them = ~us;
    const int clamped_chaos = std::clamp(chaos, kMinChaos, kMaxChaos);

    const detail::SideEval mine = detail::evaluate_side(pos, us, legacy_defense);
    const detail::SideEval theirs = detail::evaluate_side(pos, them, legacy_defense);

    TaperedScore total = mine.score - theirs.score;

    // Penalize surrendering defensive minor pieces against connected/protected passed pawns.
    // v2.0.1 dials this back slightly so active tactical play isn't over-dampened.
    const Score minor_pen_mg = legacy_defense ? 14 : 8;
    const Score minor_pen_eg = legacy_defense ? 28 : 18;
    if (mine.minor_count == 0 && theirs.connected_or_protected_passers > 0) {
        total.mg -= minor_pen_mg;
        total.eg -= minor_pen_eg;
    }
    if (theirs.minor_count == 0 && mine.connected_or_protected_passers > 0) {
        total.mg += minor_pen_mg;
        total.eg += minor_pen_eg;
    }

    // Two-weakness conversion bonus (passed pawn or 7th-rank rook vs. multi-flank weaknesses).
    if ((mine.passed_count > 0 || mine.rook_on_seventh) && theirs.has_flank_weakness) {
        total.mg += 10;
        total.eg += 24;
    }
    if ((theirs.passed_count > 0 || theirs.rook_on_seventh) && mine.has_flank_weakness) {
        total.mg -= 10;
        total.eg -= 24;
    }

    // Controlled Chaos / Alien bias scales bounded king-hunt & initiative bonuses smoothly.
    // Verified Sacrifice Discipline (v2.0.1): when a side is down meaningful material
    // (>= 150 cp), only grant full king-hunt/initiative bonuses when forcing tactics
    // (checks/captures/mating pressure) confirm real compensation.
    const int chaos_scale = 100 + (clamped_chaos * 35) / 100; // 1.00x .. 1.35x
    const int mat_diff_mg = mine.raw_material_mg - theirs.raw_material_mg;

    TaperedScore mine_atk = detail::king_attack_bonus(mine);
    TaperedScore their_atk = detail::king_attack_bonus(theirs);

    int mine_sac_scale = 100;
    if (verified_sacrifice && mat_diff_mg <= -150 && !tactical_verified) {
        mine_sac_scale = 40; // Dampen blind material-dump bonus without tactical confirmation.
    }

    mine_atk.mg = (mine_atk.mg * chaos_scale * mine_sac_scale) / 10000;
    mine_atk.eg = (mine_atk.eg * chaos_scale * mine_sac_scale) / 10000;
    their_atk.mg = (their_atk.mg * chaos_scale) / 100;
    their_atk.eg = (their_atk.eg * chaos_scale) / 100;

    TaperedScore king_atk = mine_atk - their_atk;
    king_atk.mg = std::clamp(king_atk.mg, -kMaxKingAttackBonusMg, kMaxKingAttackBonusMg);
    king_atk.eg = std::clamp(king_atk.eg, -kMaxKingAttackBonusMg / 4, kMaxKingAttackBonusMg / 4);
    total += king_atk;

    // Side-to-move tempo plus bounded attack-context initiative bonus.
    total += kTempoBonus;
    if (mine.king_attackers >= 2) {
        const int init_mg = (mine.king_attackers * 12 * chaos_scale * mine_sac_scale) / 10000;
        total.mg += static_cast<Score>(std::min(init_mg, kMaxInitiativeBonusMg));
    }

    const int phase = compute_phase(pos);
    const int eg_phase = kMaxPhase - phase;
    const Score tapered = (total.mg * phase + total.eg * eg_phase) / kMaxPhase;
    return std::clamp(tapered, -kEvalClamp, kEvalClamp);
}

} // namespace magician
