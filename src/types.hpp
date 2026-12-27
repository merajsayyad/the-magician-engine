#pragma once

#include <cstdint>
#include <string_view>

namespace magician {

using Bitboard = std::uint64_t;
using Score = std::int32_t;

inline constexpr std::string_view kEngineName = "The Magician";
inline constexpr std::string_view kEngineAuthor = "The Magician Contributors";
inline constexpr std::string_view kEngineVersion = "2.0.1";

inline constexpr int kColorCount = 2;
inline constexpr int kPieceTypeCount = 6;
inline constexpr int kPieceCount = 12;
inline constexpr int kSquareCount = 64;

inline constexpr Score kScoreZero = 0;
inline constexpr Score kScoreInf = 32000;
inline constexpr Score kScoreMate = 31000;
inline constexpr int kMaxPly = 128;

// Low-memory transposition table bounds (MB) for low-end CPU execution.
inline constexpr int kDefaultHashMB = 16;
inline constexpr int kMinHashMB = 1;
inline constexpr int kMaxHashMB = 32;

// Bounded MultiPV and Alien-Plus search configuration.
inline constexpr int kDefaultMultiPV = 1;
inline constexpr int kMinMultiPV = 1;
inline constexpr int kMaxMultiPV = 5;
inline constexpr int kDefaultContemptCp = 12;
inline constexpr int kMinContemptCp = -50;
inline constexpr int kMaxContemptCp = 50;
inline constexpr int kDefaultTargetDepth = 16;
inline constexpr int kDefaultChaos = 25;
inline constexpr int kMinChaos = 0;
inline constexpr int kMaxChaos = 100;

constexpr Score mate_in(int ply) noexcept {
    return kScoreMate - static_cast<Score>(ply);
}

constexpr Score mated_in(int ply) noexcept {
    return -kScoreMate + static_cast<Score>(ply);
}

enum class Color : std::uint8_t {
    White = 0,
    Black = 1,
    None = 2
};

enum class PieceType : std::uint8_t {
    Pawn = 0,
    Knight = 1,
    Bishop = 2,
    Rook = 3,
    Queen = 4,
    King = 5,
    None = 6
};

enum class Piece : std::uint8_t {
    WPawn = 0,
    WKnight = 1,
    WBishop = 2,
    WRook = 3,
    WQueen = 4,
    WKing = 5,
    BPawn = 6,
    BKnight = 7,
    BBishop = 8,
    BRook = 9,
    BQueen = 10,
    BKing = 11,
    None = 12
};

enum class Square : std::uint8_t {
    A1 = 0, B1, C1, D1, E1, F1, G1, H1,
    A2, B2, C2, D2, E2, F2, G2, H2,
    A3, B3, C3, D3, E3, F3, G3, H3,
    A4, B4, C4, D4, E4, F4, G4, H4,
    A5, B5, C5, D5, E5, F5, G5, H5,
    A6, B6, C6, D6, E6, F6, G6, H6,
    A7, B7, C7, D7, E7, F7, G7, H7,
    A8, B8, C8, D8, E8, F8, G8, H8,
    None = 64
};

struct EngineConfig {
    int hash_mb = kDefaultHashMB;
    int multi_pv = kDefaultMultiPV;
    int contempt_cp = kDefaultContemptCp;
    int chaos = kDefaultChaos;
    bool legacy_defense = false;
    bool verified_sacrifice = true;
};

} // namespace magician
