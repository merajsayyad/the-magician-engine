#include "../src/search.hpp"
#include "../src/tt.hpp"

#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

namespace {

struct BenchPos {
    const char* name;
    const char* fen;
    int depth;
};

int run_bench() {
    const std::vector<BenchPos> positions = {
        {"Startpos",   "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5},
        {"Kiwipete",   "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4},
        {"Pos3 (EP)",  "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5},
        {"Pos4 (Pr)",  "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4},
        {"Pos5",       "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4},
        {"Pos6",       "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4},
        {"Middlegame", "r2q1rk1/pp2bppp/2n1pn2/3p2B1/3P4/2NB1N2/PPP2PPP/R2Q1RK1 w - - 0 9", 4},
        {"Endgame",    "8/5pk1/6p1/3R4/8/2r3P1/5P1P/6K1 w - - 0 40", 5}
    };

    magician::TranspositionTable tt(magician::kDefaultHashMB);
    magician::Searcher searcher;

    std::uint64_t total_nodes = 0;
    std::int64_t total_ms = 0;

    std::cout << "The Magician Engine " << magician::kEngineVersion
              << " Benchmark (Hash=" << tt.hash_mb() << " MB)\n";
    std::cout << std::left << std::setw(12) << "Position"
              << std::right << std::setw(6) << "Depth"
              << std::setw(12) << "Nodes"
              << std::setw(10) << "Time(ms)"
              << std::setw(12) << "NPS"
              << "  Best\n";

    for (const auto& bp : positions) {
        magician::Position pos;
        if (!pos.set_fen(bp.fen)) {
            std::cerr << "[FAIL] Invalid benchmark FEN: " << bp.name << '\n';
            return 1;
        }
        tt.clear();

        magician::SearchLimits limits{};
        limits.max_depth = bp.depth;
        limits.tt = &tt;

        const auto t0 = std::chrono::steady_clock::now();
        const auto res = searcher.search(pos, limits);
        const auto t1 = std::chrono::steady_clock::now();
        const std::int64_t ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
        const std::uint64_t nps =
            (ms > 0) ? (res.nodes * 1000ULL / static_cast<std::uint64_t>(ms))
                     : (res.nodes * 1000ULL);

        total_nodes += res.nodes;
        total_ms += ms;

        std::cout << std::left << std::setw(12) << bp.name
                  << std::right << std::setw(6) << res.depth
                  << std::setw(12) << res.nodes
                  << std::setw(10) << ms
                  << std::setw(12) << nps
                  << "  " << res.best_move.to_uci() << '\n';
    }

    const std::uint64_t total_nps =
        (total_ms > 0) ? (total_nodes * 1000ULL / static_cast<std::uint64_t>(total_ms))
                       : (total_nodes * 1000ULL);

    std::cout << "TOTAL_NODES=" << total_nodes
              << " TOTAL_MS=" << total_ms
              << " TOTAL_NPS=" << total_nps << '\n';
    return 0;
}

} // namespace

int main() {
    return run_bench();
}
