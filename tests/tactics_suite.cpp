#include "../src/search.hpp"
#include "../src/tt.hpp"

#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct Puzzle {
    const char* name;
    const char* fen;
    int depth;
    const char* expected_move; // empty if any move matching exact_score is valid
    bool check_mate_score;
    magician::Score expected_score;
};

int run_tactics_suite() {
    const std::vector<Puzzle> puzzles = {
        {
            "M1 Queen mate",
            "7k/5Q2/6K1/8/8/8/8/8 w - - 0 1",
            3,
            "",
            true,
            magician::mate_in(1)
        },
        {
            "M1 Back-rank mate",
            "6k1/5ppp/8/8/8/8/4QPPP/4R1K1 w - - 0 1",
            4,
            "e2e8",
            true,
            magician::mate_in(1)
        },
        {
            "M2 Back-rank deflection sacrifice",
            "r5k1/5ppp/8/8/8/8/4QPPP/4R1K1 w - - 0 1",
            5,
            "e2e8",
            true,
            magician::mate_in(3)
        },
        {
            "M1 Scholar-style f7 mate",
            "r1bqk2r/pppp1ppp/2n2n2/2b1p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 0 1",
            3,
            "h5f7",
            true,
            magician::mate_in(1)
        },
        {
            "Tactical capture: win hanging rook",
            "4k3/8/8/8/3r4/8/8/3QK3 w - - 0 1",
            3,
            "d1d4",
            false,
            0
        },
        {
            "Tactical fork/capture: win hanging queen",
            "6k1/5ppp/8/8/3q4/8/5PPP/3R2K1 w - - 0 1",
            3,
            "d1d4",
            false,
            0
        },
        {
            "Shortest-mate over M2 (Rook back rank)",
            "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1",
            4,
            "a1a8",
            true,
            magician::mate_in(1)
        }
    };

    // v2.0 Avoidance & Endgame Conversion Regression Checks.
    // Note: Exact Irina-match PGN/FENs were not present in the repo; these are
    // representative synthetic analogs for the described greedy-capture vs.
    // back-rank/luft/rook-activity scenarios (28.Be3, 29.Bxd4, 30.Qc5 analogs).
    struct AvoidanceCheck {
        const char* name;
        const char* fen;
        int depth;
        const char* forbidden_move; // must NOT be played
    };

    const std::vector<AvoidanceCheck> avoidances = {
        {
            "Avoidance: do not grab a-pawn when back-rank mate threatens",
            "6k1/5ppp/8/8/8/P7/r4PPP/1Q2R1K1 b - - 0 1",
            4,
            "a2a3"
        },
        {
            "Avoidance: do not play greedy capture leaving boxed king mated",
            "3r2k1/5ppp/8/8/p7/8/5PPP/R5K1 w - - 0 1",
            4,
            "a1a4"
        },
        {
            "Rook endgame conversion: do not repeat passive check/shuffle with passed pawn",
            "6k1/8/8/8/3PK3/8/8/3R4 w - - 6 45",
            4,
            "d1a1"
        },
        {
            // v2.0.1 mandatory regression avoidance analog: Pferdchen_spring 28... Ka8 (avoiding 29. Re5??).
            // Exact external PGN was not present in the repo; this synthetic analog captures the
            // cornered Ka8 geometry where blindly playing 29. Re5?? drops the rook / loses on e5.
            "Pferdchen_spring 28... Ka8 analog: avoid 29. Re5?? blunder",
            "k2r4/pp6/8/4q3/8/8/PP3PPP/4R1K1 w - - 0 29",
            4,
            "e1e5"
        }
    };

    magician::TranspositionTable tt(magician::kDefaultHashMB);
    magician::Searcher searcher;
    int failures = 0;

    for (const auto& pz : puzzles) {
        magician::Position pos;
        if (!pos.set_fen(pz.fen)) {
            std::cerr << "[FAIL] " << pz.name << ": invalid FEN\n";
            ++failures;
            continue;
        }
        tt.clear();
        magician::SearchLimits lim{};
        lim.max_depth = pz.depth;
        lim.tt = &tt;
        const auto res = searcher.search(pos, lim);

        const std::string got_move = res.best_move.to_uci();
        const bool move_ok = (std::string_view(pz.expected_move).empty() ||
                              got_move == pz.expected_move);
        const bool score_ok = (!pz.check_mate_score || res.score == pz.expected_score);

        if (!move_ok || !score_ok) {
            std::cerr << "[FAIL] " << pz.name
                      << ": got move=" << got_move << " score=" << res.score
                      << " expected move=" << pz.expected_move;
            if (pz.check_mate_score) {
                std::cerr << " score=" << pz.expected_score;
            }
            std::cerr << '\n';
            ++failures;
        } else {
            std::cout << "[PASS] " << pz.name
                      << ": move=" << got_move << " score=" << res.score << '\n';
        }
    }

    for (const auto& av : avoidances) {
        magician::Position pos;
        if (!pos.set_fen(av.fen)) {
            std::cerr << "[FAIL] " << av.name << ": invalid FEN\n";
            ++failures;
            continue;
        }
        tt.clear();
        magician::SearchLimits lim{};
        lim.max_depth = av.depth;
        lim.tt = &tt;
        const auto res = searcher.search(pos, lim);
        const std::string got_move = res.best_move.to_uci();
        if (got_move == av.forbidden_move) {
            std::cerr << "[FAIL] " << av.name
                      << ": played forbidden move=" << got_move
                      << " score=" << res.score << '\n';
            ++failures;
        } else {
            std::cout << "[PASS] " << av.name
                      << ": avoided=" << av.forbidden_move
                      << " chose=" << got_move << " score=" << res.score << '\n';
        }
    }

    return failures == 0 ? 0 : 1;
}

} // namespace

int main() {
    const int rc = run_tactics_suite();
    if (rc == 0) {
        std::cout << "ALL V2.0.1 TACTICS, AVOIDANCE & ENDGAME PUZZLES PASSED.\n";
    }
    return rc;
}
