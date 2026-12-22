#pragma once

#include "types.hpp"

#include <array>
#include <bit>
#include <cstdint>

namespace magician {

inline constexpr Bitboard kFileA = 0x0101010101010101ULL;
inline constexpr Bitboard kFileB = kFileA << 1;
inline constexpr Bitboard kFileG = kFileA << 6;
inline constexpr Bitboard kFileH = kFileA << 7;
inline constexpr Bitboard kNotFileA = ~kFileA;
inline constexpr Bitboard kNotFileH = ~kFileH;
inline constexpr Bitboard kNotFileAB = ~(kFileA | kFileB);
inline constexpr Bitboard kNotFileGH = ~(kFileG | kFileH);

inline constexpr Bitboard kRank1 = 0x00000000000000FFULL;
inline constexpr Bitboard kRank2 = kRank1 << 8;
inline constexpr Bitboard kRank4 = kRank1 << 24;
inline constexpr Bitboard kRank5 = kRank1 << 32;
inline constexpr Bitboard kRank7 = kRank1 << 48;
inline constexpr Bitboard kRank8 = kRank1 << 56;

constexpr int sq_index(Square s) noexcept {
    return static_cast<int>(s);
}

constexpr int file_of(Square s) noexcept {
    return sq_index(s) & 7;
}

constexpr int rank_of(Square s) noexcept {
    return sq_index(s) >> 3;
}

constexpr Square make_square(int file, int rank) noexcept {
    return static_cast<Square>((rank << 3) | file);
}

constexpr Bitboard square_bb(Square s) noexcept {
    return 1ULL << sq_index(s);
}

constexpr Color operator~(Color c) noexcept {
    return static_cast<Color>(static_cast<std::uint8_t>(c) ^ 1U);
}

constexpr int color_index(Color c) noexcept {
    return static_cast<int>(c);
}

constexpr Piece make_piece(Color c, PieceType pt) noexcept {
    return static_cast<Piece>(color_index(c) * kPieceTypeCount + static_cast<int>(pt));
}

constexpr Color piece_color(Piece p) noexcept {
    return p == Piece::None
        ? Color::None
        : static_cast<Color>(static_cast<int>(p) / kPieceTypeCount);
}

constexpr PieceType piece_type(Piece p) noexcept {
    return p == Piece::None
        ? PieceType::None
        : static_cast<PieceType>(static_cast<int>(p) % kPieceTypeCount);
}

constexpr int popcount(Bitboard bb) noexcept {
    return std::popcount(bb);
}

constexpr Square lsb(Bitboard bb) noexcept {
    return static_cast<Square>(std::countr_zero(bb));
}

constexpr Square pop_lsb(Bitboard& bb) noexcept {
    const Square s = lsb(bb);
    bb &= bb - 1ULL;
    return s;
}

namespace detail {

constexpr Bitboard compute_knight_attacks(int sq) noexcept {
    const Bitboard b = 1ULL << sq;
    Bitboard atk = 0;
    atk |= (b << 17) & kNotFileA;
    atk |= (b << 15) & kNotFileH;
    atk |= (b << 10) & kNotFileAB;
    atk |= (b << 6)  & kNotFileGH;
    atk |= (b >> 17) & kNotFileH;
    atk |= (b >> 15) & kNotFileA;
    atk |= (b >> 10) & kNotFileGH;
    atk |= (b >> 6)  & kNotFileAB;
    return atk;
}

constexpr Bitboard compute_king_attacks(int sq) noexcept {
    const Bitboard b = 1ULL << sq;
    Bitboard atk = 0;
    atk |= (b << 8) | (b >> 8);
    atk |= ((b << 1) | (b << 9) | (b >> 7)) & kNotFileA;
    atk |= ((b >> 1) | (b >> 9) | (b << 7)) & kNotFileH;
    return atk;
}

constexpr Bitboard compute_pawn_attacks(int color, int sq) noexcept {
    const Bitboard b = 1ULL << sq;
    if (color == 0) {
        return ((b << 7) & kNotFileH) | ((b << 9) & kNotFileA);
    }
    return ((b >> 9) & kNotFileH) | ((b >> 7) & kNotFileA);
}

constexpr std::array<Bitboard, kSquareCount> make_knight_table() noexcept {
    std::array<Bitboard, kSquareCount> t{};
    for (int sq = 0; sq < kSquareCount; ++sq) {
        t[sq] = compute_knight_attacks(sq);
    }
    return t;
}

constexpr std::array<Bitboard, kSquareCount> make_king_table() noexcept {
    std::array<Bitboard, kSquareCount> t{};
    for (int sq = 0; sq < kSquareCount; ++sq) {
        t[sq] = compute_king_attacks(sq);
    }
    return t;
}

constexpr std::array<std::array<Bitboard, kSquareCount>, kColorCount> make_pawn_table() noexcept {
    std::array<std::array<Bitboard, kSquareCount>, kColorCount> t{};
    for (int c = 0; c < kColorCount; ++c) {
        for (int sq = 0; sq < kSquareCount; ++sq) {
            t[c][sq] = compute_pawn_attacks(c, sq);
        }
    }
    return t;
}

// First-rank slider lookup for compact kindergarten bitboards (512 bytes total).
constexpr std::array<std::array<std::uint8_t, 64>, 8> make_first_rank_attacks() noexcept {
    std::array<std::array<std::uint8_t, 64>, 8> table{};
    for (int file = 0; file < 8; ++file) {
        for (int inner_occ = 0; inner_occ < 64; ++inner_occ) {
            const int occ = inner_occ << 1;
            int atk = 0;
            for (int f = file + 1; f < 8; ++f) {
                atk |= (1 << f);
                if (occ & (1 << f)) break;
            }
            for (int f = file - 1; f >= 0; --f) {
                atk |= (1 << f);
                if (occ & (1 << f)) break;
            }
            table[file][inner_occ] = static_cast<std::uint8_t>(atk);
        }
    }
    return table;
}

inline constexpr auto kKnightAttacks = make_knight_table();
inline constexpr auto kKingAttacks = make_king_table();
inline constexpr auto kPawnAttacks = make_pawn_table();
inline constexpr auto kFirstRankAttacks = make_first_rank_attacks();

constexpr Bitboard compute_rank_mask(int sq) noexcept {
    return kRank1 << ((sq >> 3) << 3);
}

constexpr Bitboard compute_file_mask(int sq) noexcept {
    return kFileA << (sq & 7);
}

constexpr Bitboard compute_diag_mask(int sq) noexcept {
    const int r = sq >> 3;
    const int f = sq & 7;
    Bitboard m = 0;
    for (int i = 1; r + i < 8 && f + i < 8; ++i) m |= 1ULL << (((r + i) << 3) | (f + i));
    for (int i = 1; r - i >= 0 && f - i >= 0; ++i) m |= 1ULL << (((r - i) << 3) | (f - i));
    return m;
}

constexpr Bitboard compute_anti_diag_mask(int sq) noexcept {
    const int r = sq >> 3;
    const int f = sq & 7;
    Bitboard m = 0;
    for (int i = 1; r + i < 8 && f - i >= 0; ++i) m |= 1ULL << (((r + i) << 3) | (f - i));
    for (int i = 1; r - i >= 0 && f + i < 8; ++i) m |= 1ULL << (((r - i) << 3) | (f + i));
    return m;
}

constexpr std::array<Bitboard, kSquareCount> make_mask_table(Bitboard (*fn)(int)) noexcept {
    std::array<Bitboard, kSquareCount> t{};
    for (int sq = 0; sq < kSquareCount; ++sq) {
        t[sq] = fn(sq);
    }
    return t;
}

inline constexpr auto kRankMask = make_mask_table(&compute_rank_mask);
inline constexpr auto kFileMask = make_mask_table(&compute_file_mask);
inline constexpr auto kDiagMask = make_mask_table(&compute_diag_mask);
inline constexpr auto kAntiDiagMask = make_mask_table(&compute_anti_diag_mask);

constexpr Bitboard byteswap64(Bitboard x) noexcept {
    return ((x & 0x00000000000000FFULL) << 56) |
           ((x & 0x000000000000FF00ULL) << 40) |
           ((x & 0x0000000000FF0000ULL) << 24) |
           ((x & 0x00000000FF000000ULL) << 8)  |
           ((x & 0x000000FF00000000ULL) >> 8)  |
           ((x & 0x0000FF0000000000ULL) >> 24) |
           ((x & 0x00FF000000000000ULL) >> 40) |
           ((x & 0xFF00000000000000ULL) >> 56);
}

// Hyperbola Quintessence: exact, zero-table slider ray attacks using occupancy.
constexpr Bitboard line_attacks(Bitboard occ, Bitboard slider, Bitboard mask) noexcept {
    const Bitboard forward = (occ & mask) - (slider << 1);
    const Bitboard reverse = byteswap64(byteswap64(occ & mask) - (byteswap64(slider) << 1));
    return (forward ^ reverse) & mask;
}

} // namespace detail

constexpr Bitboard pawn_attacks(Color c, Square s) noexcept {
    return detail::kPawnAttacks[color_index(c)][sq_index(s)];
}

constexpr Bitboard knight_attacks(Square s) noexcept {
    return detail::kKnightAttacks[sq_index(s)];
}

constexpr Bitboard king_attacks(Square s) noexcept {
    return detail::kKingAttacks[sq_index(s)];
}

constexpr Bitboard rank_attacks(Square s, Bitboard occ) noexcept {
    const int r = rank_of(s);
    const int f = file_of(s);
    const int inner_occ = static_cast<int>((occ >> (r * 8 + 1)) & 0x3FULL);
    return static_cast<Bitboard>(detail::kFirstRankAttacks[f][inner_occ]) << (r * 8);
}

constexpr Bitboard file_attacks(Square s, Bitboard occ) noexcept {
    const int sq = sq_index(s);
    const Bitboard mask = detail::kFileMask[sq];
    return detail::line_attacks(occ, 1ULL << sq, mask);
}

constexpr Bitboard rook_attacks(Square s, Bitboard occ) noexcept {
    return rank_attacks(s, occ) | file_attacks(s, occ);
}

constexpr Bitboard bishop_attacks(Square s, Bitboard occ) noexcept {
    const int sq = sq_index(s);
    const Bitboard slider = 1ULL << sq;
    const Bitboard d = detail::kDiagMask[sq];
    const Bitboard a = detail::kAntiDiagMask[sq];
    return detail::line_attacks(occ, slider, d) | detail::line_attacks(occ, slider, a);
}

constexpr Bitboard queen_attacks(Square s, Bitboard occ) noexcept {
    return rook_attacks(s, occ) | bishop_attacks(s, occ);
}

} // namespace magician
