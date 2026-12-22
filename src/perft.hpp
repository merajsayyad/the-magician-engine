#pragma once

#include "movegen.hpp"
#include "position.hpp"

#include <cstdint>
#include <utility>
#include <vector>

namespace magician {

inline std::uint64_t perft(Position& pos, int depth) noexcept {
    if (depth <= 0) {
        return 1ULL;
    }

    MoveList moves;
    generate_legal_moves(pos, moves);

    if (depth == 1) {
        return static_cast<std::uint64_t>(moves.size());
    }

    std::uint64_t nodes = 0;
    StateInfo st{};
    for (const Move m : moves) {
        pos.make_move(m, st);
        nodes += perft(pos, depth - 1);
        pos.unmake_move(m, st);
    }
    return nodes;
}

inline std::vector<std::pair<Move, std::uint64_t>> divide(Position& pos, int depth) {
    std::vector<std::pair<Move, std::uint64_t>> results;
    if (depth <= 0) {
        return results;
    }

    MoveList moves;
    generate_legal_moves(pos, moves);
    results.reserve(moves.size());

    StateInfo st{};
    for (const Move m : moves) {
        pos.make_move(m, st);
        const std::uint64_t count = perft(pos, depth - 1);
        pos.unmake_move(m, st);
        results.emplace_back(m, count);
    }
    return results;
}

} // namespace magician
