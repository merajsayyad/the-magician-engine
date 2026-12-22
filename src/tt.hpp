#pragma once

#include "bitboard.hpp"
#include "position.hpp"
#include "types.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace magician {

namespace zobrist {

constexpr std::uint64_t splitmix64(std::uint64_t& state) noexcept {
    std::uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

struct Keys {
    std::array<std::array<std::uint64_t, kSquareCount>, kPieceCount> pieces{};
    std::uint64_t side_to_move = 0;
    std::array<std::uint64_t, 16> castling{};
    std::array<std::uint64_t, 8> ep_file{};
};

constexpr Keys make_keys() noexcept {
    // Fixed deterministic seed (100% original).
    std::uint64_t seed = 0x4D4147494349414EULL; // "MAGICIAN"
    Keys k{};
    for (int p = 0; p < kPieceCount; ++p) {
        for (int sq = 0; sq < kSquareCount; ++sq) {
            k.pieces[static_cast<std::size_t>(p)][static_cast<std::size_t>(sq)] = splitmix64(seed);
        }
    }
    k.side_to_move = splitmix64(seed);
    for (int i = 0; i < 16; ++i) {
        k.castling[static_cast<std::size_t>(i)] = splitmix64(seed);
    }
    for (int f = 0; f < 8; ++f) {
        k.ep_file[static_cast<std::size_t>(f)] = splitmix64(seed);
    }
    return k;
}

inline constexpr Keys kKeys = make_keys();

inline std::uint64_t compute(const Position& pos) noexcept {
    std::uint64_t key = 0;
    for (int p = 0; p < kPieceCount; ++p) {
        Bitboard bb = pos.pieces(static_cast<Piece>(p));
        while (bb) {
            const Square sq = pop_lsb(bb);
            key ^= kKeys.pieces[static_cast<std::size_t>(p)][static_cast<std::size_t>(sq_index(sq))];
        }
    }
    if (pos.side_to_move() == Color::Black) {
        key ^= kKeys.side_to_move;
    }
    key ^= kKeys.castling[static_cast<std::size_t>(pos.castling_rights() & 0x0FU)];
    const Square ep = pos.ep_square();
    if (ep != Square::None) {
        key ^= kKeys.ep_file[static_cast<std::size_t>(file_of(ep))];
    }
    return key;
}

} // namespace zobrist

enum class TTBound : std::uint8_t {
    None = 0,
    Exact = 1,
    Lower = 2,
    Upper = 3
};

struct TTEntry {
    std::uint64_t key = 0;
    std::int16_t score = 0;
    Move best_move{};
    std::int8_t depth = -1;
    TTBound bound = TTBound::None;
    std::uint8_t age = 0;
    std::uint8_t reserved = 0;
};

static_assert(sizeof(TTEntry) == 16, "TTEntry must remain compact (16 bytes)");

inline constexpr Score score_to_tt(Score score, int ply) noexcept {
    if (score >= kScoreMate - kMaxPly) {
        return score + static_cast<Score>(ply);
    }
    if (score <= -kScoreMate + kMaxPly) {
        return score - static_cast<Score>(ply);
    }
    return score;
}

inline constexpr Score score_from_tt(Score score, int ply) noexcept {
    if (score >= kScoreMate - kMaxPly) {
        return score - static_cast<Score>(ply);
    }
    if (score <= -kScoreMate + kMaxPly) {
        return score + static_cast<Score>(ply);
    }
    return score;
}

class TranspositionTable {
public:
    explicit TranspositionTable(int hash_mb = kDefaultHashMB) {
        resize(hash_mb);
    }

    void resize(int hash_mb) {
        hash_mb_ = std::clamp(hash_mb, kMinHashMB, kMaxHashMB);
        const std::size_t max_bytes = static_cast<std::size_t>(hash_mb_) * 1024ULL * 1024ULL;
        const std::size_t max_entries = max_bytes / sizeof(TTEntry);
        const std::size_t pow2_entries = std::bit_floor(std::max<std::size_t>(1, max_entries));

        entries_.assign(pow2_entries, TTEntry{});
        mask_ = pow2_entries - 1;
        age_ = 0;
    }

    void clear() noexcept {
        std::fill(entries_.begin(), entries_.end(), TTEntry{});
        age_ = 0;
    }

    void new_search() noexcept {
        ++age_;
    }

    bool probe(std::uint64_t key, TTEntry& out) const noexcept {
        if (entries_.empty()) {
            return false;
        }
        const TTEntry& e = entries_[key & mask_];
        if (e.bound != TTBound::None && e.key == key) {
            out = e;
            return true;
        }
        return false;
    }

    void store(std::uint64_t key,
               Score score,
               Move best_move,
               int depth,
               TTBound bound,
               int ply) noexcept {
        if (entries_.empty() || bound == TTBound::None) {
            return;
        }
        TTEntry& e = entries_[key & mask_];
        const bool empty = (e.bound == TTBound::None);
        const bool stale = (e.age != age_);
        const bool same_key = (e.key == key);
        const int clamped_depth = std::clamp(depth, -1, 127);

        // Depth-preferred / age replacement policy.
        const bool should_replace =
            empty ||
            stale ||
            bound == TTBound::Exact ||
            (same_key && clamped_depth >= static_cast<int>(e.depth)) ||
            (!same_key && clamped_depth > static_cast<int>(e.depth));

        if (!should_replace) {
            return;
        }

        e.key = key;
        e.score = static_cast<std::int16_t>(score_to_tt(score, ply));
        if (!best_move.is_null() || !same_key) {
            e.best_move = best_move;
        }
        e.depth = static_cast<std::int8_t>(clamped_depth);
        e.bound = bound;
        e.age = age_;
    }

    std::size_t entry_count() const noexcept { return entries_.size(); }
    std::size_t byte_size() const noexcept { return entries_.size() * sizeof(TTEntry); }
    int hash_mb() const noexcept { return hash_mb_; }

private:
    std::vector<TTEntry> entries_;
    std::size_t mask_ = 0;
    int hash_mb_ = kDefaultHashMB;
    std::uint8_t age_ = 0;
};

} // namespace magician
