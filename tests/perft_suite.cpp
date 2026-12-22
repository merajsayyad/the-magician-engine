#include "../src/perft.hpp"

#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>

namespace {

struct PerftCase {
    const char* name;
    const char* fen;
    std::vector<std::pair<int, std::uint64_t>> expected;
};

int run_perft_suite() {
    const std::vector<PerftCase> cases = {
        {
            "Startpos",
            "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
            {{1, 20}, {2, 400}, {3, 8902}, {4, 197281}, {5, 4865609}}
        },
        {
            "Kiwipete (Pos 2)",
            "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
            {{1, 48}, {2, 2039}, {3, 97862}, {4, 4085603}}
        },
        {
            "Position 3 (EP & Rank Pins)",
            "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
            {{1, 14}, {2, 191}, {3, 2812}, {4, 43238}, {5, 674624}}
        },
        {
            "Position 4 (Promotions & Castling)",
            "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
            {{1, 6}, {2, 264}, {3, 9467}, {4, 422333}}
        },
        {
            "Position 5",
            "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
            {{1, 44}, {2, 1486}, {3, 62379}, {4, 2103487}}
        },
        {
            "Position 6",
            "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
            {{1, 46}, {2, 2079}, {3, 89890}, {4, 3894594}}
        }
    };

    int failures = 0;

    for (const auto& tc : cases) {
        magician::Position pos;
        if (!pos.set_fen(tc.fen)) {
            std::cerr << "[FAIL] " << tc.name << ": valid FEN rejected\n";
            ++failures;
            continue;
        }
        const magician::Position snapshot = pos;
        for (const auto& [depth, expected] : tc.expected) {
            const std::uint64_t got = magician::perft(pos, depth);
            if (got != expected) {
                std::cerr << "[FAIL] " << tc.name << " D" << depth
                          << ": expected " << expected << ", got " << got << '\n';
                ++failures;
            } else {
                std::cout << "[PASS] " << tc.name << " D" << depth << " = " << got << '\n';
            }
            if (!(pos == snapshot)) {
                std::cerr << "[FAIL] " << tc.name << " D" << depth
                          << ": unmake_move failed to restore exact position state\n";
                ++failures;
            }
        }
    }

    // Divide consistency check on Kiwipete D3.
    {
        magician::Position pos;
        if (!pos.set_fen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1")) {
            std::cerr << "[FAIL] Divide Kiwipete D3: valid FEN rejected\n";
            ++failures;
        } else {
            const auto divs = magician::divide(pos, 3);
            std::uint64_t sum = 0;
            for (const auto& [m, count] : divs) {
                (void)m;
                sum += count;
            }
            if (sum != 97862ULL) {
                std::cerr << "[FAIL] Divide Kiwipete D3 sum: expected 97862, got " << sum << '\n';
                ++failures;
            } else {
                std::cout << "[PASS] Divide Kiwipete D3 sum = " << sum << '\n';
            }
        }
    }

    // Strict invalid FEN rejection checks.
    const std::vector<const char*> bad_fens = {
        "",
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP w KQkq - 0 1",          // 7 ranks
        "rnbqkbnr/pppppppp/9/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",  // rank width > 8
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNX w KQkq - 0 1",  // invalid piece
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR x KQkq - 0 1",  // invalid stm
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQKq - 0 1",  // duplicate castle
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq e4 0 1", // wrong EP rank
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - x 1",  // non-numeric halfmove
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 0",  // fullmove 0
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0",    // missing fullmove
        "rnbq1bnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",  // missing black king
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNK w KQkq - 0 1",  // duplicate white king
        "4k3/8/8/8/8/8/4Q3/4K3 w - - 0 1",                           // opponent king in check
        "4k3/8/8/8/8/8/8/P3K3 w - - 0 1",                            // white pawn on rank 1
        "4k2p/8/8/8/8/8/8/4K3 w - - 0 1",                            // black pawn on rank 8
        "r3k3/8/8/8/8/8/8/4K3 w K - 0 1",                            // WK castle without H1 rook
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq e6 0 1"  // EP square without adj pawn
    };

    magician::Position guard;
    guard.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    const magician::Position guard_snapshot = guard;
    for (const char* bad : bad_fens) {
        if (guard.set_fen(bad)) {
            std::cerr << "[FAIL] Invalid FEN accepted: \"" << bad << "\"\n";
            ++failures;
        } else if (!(guard == guard_snapshot)) {
            std::cerr << "[FAIL] Invalid FEN corrupted prior state: \"" << bad << "\"\n";
            ++failures;
        }
    }
    std::cout << "[PASS] Invalid FEN checks (" << bad_fens.size() << " cases rejected cleanly)\n";

    return failures == 0 ? 0 : 1;
}

} // namespace

int main() {
    const int rc = run_perft_suite();
    if (rc == 0) {
        std::cout << "ALL V1.1 PERFT & FEN TESTS PASSED.\n";
    }
    return rc;
}
