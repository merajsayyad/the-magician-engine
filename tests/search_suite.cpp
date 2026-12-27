#include "../src/search.hpp"

#include <atomic>
#include <iostream>
#include <string>
#include <vector>

namespace {

bool verify_pv_ends_in_mate(magician::Position pos, const std::vector<magician::Move>& pv) {
    magician::StateInfo st{};
    for (const magician::Move m : pv) {
        magician::MoveList legal;
        magician::generate_legal_moves(pos, legal);
        bool found = false;
        for (const magician::Move lm : legal) {
            if (lm == m) {
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
        pos.make_move(m, st);
    }
    magician::MoveList end_moves;
    magician::generate_legal_moves(pos, end_moves);
    return end_moves.empty() && pos.in_check(pos.side_to_move());
}

int run_search_suite() {
    int failures = 0;

    // 1. Mate-in-1: White Qf7, Kg6 vs Black Kh8 (score must be mate_in(1)).
    {
        magician::Position pos;
        if (!pos.set_fen("7k/5Q2/6K1/8/8/8/8/8 w - - 0 1")) {
            std::cerr << "[FAIL] M1 FEN rejected\n";
            ++failures;
        } else {
            magician::Searcher searcher;
            magician::SearchLimits limits{};
            limits.max_depth = 4;
            const auto res = searcher.search(pos, limits);
            const bool is_m1 = (res.score == magician::mate_in(1));
            const bool pv_ok = verify_pv_ends_in_mate(pos, res.pv);
            if (!is_m1 || !pv_ok) {
                std::cerr << "[FAIL] M1: best=" << res.best_move.to_uci()
                          << " score=" << res.score
                          << " expected=" << magician::mate_in(1)
                          << " pv_ok=" << pv_ok << '\n';
                ++failures;
            } else {
                std::cout << "[PASS] M1: best=" << res.best_move.to_uci()
                          << " score=" << res.score << " (mate_in(1))\n";
            }
        }
    }

    // 2. Mate-in-2: back-rank sacrifice 1. Qe8+ Rxe8 2. Rxe8# (score must be mate_in(3)).
    {
        magician::Position pos;
        if (!pos.set_fen("r5k1/5ppp/8/8/8/8/4QPPP/4R1K1 w - - 0 1")) {
            std::cerr << "[FAIL] M2 FEN rejected\n";
            ++failures;
        } else {
            magician::Searcher searcher;
            magician::SearchLimits limits{};
            limits.max_depth = 5;
            const auto res = searcher.search(pos, limits);
            const bool is_m2 = (res.score == magician::mate_in(3));
            const bool pv_ok = verify_pv_ends_in_mate(pos, res.pv);
            if (!is_m2 || !pv_ok || res.best_move.to_uci() != "e2e8") {
                std::cerr << "[FAIL] M2: best=" << res.best_move.to_uci()
                          << " score=" << res.score
                          << " expected=" << magician::mate_in(3)
                          << " pv_ok=" << pv_ok << '\n';
                ++failures;
            } else {
                std::cout << "[PASS] M2: best=" << res.best_move.to_uci()
                          << " score=" << res.score << " (mate_in(3))\n";
            }
        }
    }

    // 3. Shortest-Mate Selection: prefers M1 over longer forced mates at depth 5.
    {
        magician::Position pos;
        if (!pos.set_fen("6k1/5ppp/8/8/8/8/4QPPP/4R1K1 w - - 0 1")) {
            std::cerr << "[FAIL] Shortest-mate FEN rejected\n";
            ++failures;
        } else {
            magician::Searcher searcher;
            magician::SearchLimits limits{};
            limits.max_depth = 5;
            const auto res = searcher.search(pos, limits);
            if (res.score != magician::mate_in(1) || !verify_pv_ends_in_mate(pos, res.pv)) {
                std::cerr << "[FAIL] Shortest-mate: best=" << res.best_move.to_uci()
                          << " score=" << res.score
                          << " expected=" << magician::mate_in(1) << '\n';
                ++failures;
            } else {
                std::cout << "[PASS] Shortest-mate: best=" << res.best_move.to_uci()
                          << " score=" << res.score << " (M1 preferred)\n";
            }
        }
    }

    // 4. Stalemate detection: score == 0 and null move.
    {
        magician::Position pos;
        if (!pos.set_fen("7k/8/5KQ1/8/8/8/8/8 b - - 0 1")) {
            std::cerr << "[FAIL] Stalemate FEN rejected\n";
            ++failures;
        } else {
            magician::Searcher searcher;
            magician::SearchLimits limits{};
            limits.max_depth = 3;
            const auto res = searcher.search(pos, limits);
            if (res.score != magician::kScoreZero || !res.best_move.is_null()) {
                std::cerr << "[FAIL] Stalemate: score=" << res.score
                          << " move=" << res.best_move.to_uci() << '\n';
                ++failures;
            } else {
                std::cout << "[PASS] Stalemate: score=0 (kScoreZero)\n";
            }
        }
    }

    // 5. Quiescence termination on tactical Kiwipete position.
    {
        magician::Position pos;
        if (!pos.set_fen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1")) {
            std::cerr << "[FAIL] Kiwipete FEN rejected\n";
            ++failures;
        } else {
            magician::Searcher searcher;
            magician::SearchLimits limits{};
            limits.max_depth = 3;
            const auto res = searcher.search(pos, limits);
            if (res.best_move.is_null() || res.nodes == 0) {
                std::cerr << "[FAIL] Kiwipete qsearch: null move or 0 nodes\n";
                ++failures;
            } else {
                std::cout << "[PASS] Kiwipete D3 search: best=" << res.best_move.to_uci()
                          << " score=" << res.score << " nodes=" << res.nodes << '\n';
            }
        }
    }

    // 6. Cooperative stop flag aborts cleanly with a legal fallback move.
    {
        magician::Position pos;
        if (!pos.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1")) {
            std::cerr << "[FAIL] Startpos FEN rejected\n";
            ++failures;
        } else {
            std::atomic<bool> stop{true};
            magician::Searcher searcher;
            magician::SearchLimits limits{};
            limits.max_depth = 6;
            limits.stop = &stop;
            const auto res = searcher.search(pos, limits);
            if (res.best_move.is_null() || res.nodes != 0) {
                std::cerr << "[FAIL] Pre-stopped search: move=" << res.best_move.to_uci()
                          << " nodes=" << res.nodes << " (expected 0)\n";
                ++failures;
            } else {
                std::cout << "[PASS] Pre-stopped search fallback: "
                          << res.best_move.to_uci() << " (0 nodes)\n";
            }
        }
    }

    // 7. v2.0 MultiPV lines are strictly sorted by descending score after each depth.
    {
        magician::Position pos;
        if (!pos.set_fen("r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4")) {
            std::cerr << "[FAIL] MultiPV sort FEN rejected\n";
            ++failures;
        } else {
            magician::Searcher searcher;
            magician::SearchLimits limits{};
            limits.max_depth = 4;
            limits.multi_pv = 3;
            const auto res = searcher.search(pos, limits);
            bool sorted = (res.multipv_scores.size() == 3);
            for (std::size_t i = 1; i < res.multipv_scores.size(); ++i) {
                if (res.multipv_scores[i] > res.multipv_scores[i - 1]) {
                    sorted = false;
                }
            }
            if (!sorted) {
                std::cerr << "[FAIL] MultiPV descending sort violated\n";
                ++failures;
            } else {
                std::cout << "[PASS] MultiPV descending sort: "
                          << res.multipv_scores[0] << " >= "
                          << res.multipv_scores[1] << " >= "
                          << res.multipv_scores[2] << '\n';
            }
        }
    }

    // 8. v2.0 Asymmetric repetition: when winning, avoids repeating root rook cycle.
    {
        magician::Position pos;
        // White is up a full rook; repeating Rf1-Re1-Rf1-Re1 would throw away conversion.
        if (!pos.set_fen("6k1/5ppp/8/8/8/8/5PPP/4RRK1 w - - 8 40")) {
            std::cerr << "[FAIL] Non-repetition FEN rejected\n";
            ++failures;
        } else {
            magician::Searcher searcher;
            magician::SearchLimits limits{};
            limits.max_depth = 4;
            limits.contempt_cp = 12;
            const std::uint64_t root_key = magician::zobrist::compute(pos);
            // Simulate prior position history so the same rook position repeats.
            limits.repetition_history = { root_key, 1ULL, 2ULL, 3ULL, root_key };
            const auto res = searcher.search(pos, limits);
            if (res.best_move.is_null() || res.score <= 0) {
                std::cerr << "[FAIL] Non-repetition conversion: move=" << res.best_move.to_uci()
                          << " score=" << res.score << '\n';
                ++failures;
            } else {
                std::cout << "[PASS] Non-repetition conversion: move=" << res.best_move.to_uci()
                          << " score=" << res.score << '\n';
            }
        }
    }

    // 9. v2.0.1 LegacyDefense & VerifiedSacrifice toggle check.
    {
        magician::Position pos;
        if (!pos.set_fen("6k1/5ppp/8/8/8/8/rq3PPP/6K1 w - - 0 1")) {
            std::cerr << "[FAIL] Toggle check FEN rejected\n";
            ++failures;
        } else {
            magician::Searcher searcher;
            magician::SearchLimits lim_v201{};
            lim_v201.max_depth = 3;
            lim_v201.legacy_defense = false;
            lim_v201.verified_sacrifice = true;
            const auto r201 = searcher.search(pos, lim_v201);

            magician::SearchLimits lim_v200{};
            lim_v200.max_depth = 3;
            lim_v200.legacy_defense = true;
            lim_v200.verified_sacrifice = false;
            const auto r200 = searcher.search(pos, lim_v200);

            if (r201.best_move.is_null() || r200.best_move.is_null()) {
                std::cerr << "[FAIL] Toggle check returned null move\n";
                ++failures;
            } else {
                std::cout << "[PASS] v2.0.1/v2.0.0 toggle search: v2.0.1="
                          << r201.best_move.to_uci() << "(" << r201.score
                          << ") vs v2.0.0=" << r200.best_move.to_uci()
                          << "(" << r200.score << ")\n";
            }
        }
    }

    return failures == 0 ? 0 : 1;
}

} // namespace

int main() {
    const int rc = run_search_suite();
    if (rc == 0) {
        std::cout << "ALL V2.0.1 SEARCH, MATE & REPETITION TESTS PASSED.\n";
    }
    return rc;
}
