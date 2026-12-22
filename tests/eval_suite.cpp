#include "../src/eval.hpp"
#include "../src/search.hpp"

#include <cstdlib>
#include <iostream>
#include <utility>
#include <vector>

namespace {

int run_eval_suite() {
    int failures = 0;

    auto check = [&](bool cond, const char* msg) {
        if (!cond) {
            std::cerr << "[FAIL] " << msg << '\n';
            ++failures;
        } else {
            std::cout << "[PASS] " << msg << '\n';
        }
    };

    // 1. Exact color symmetry across mirrored positions.
    const std::vector<std::pair<const char*, const char*>> mirror_pairs = {
        {
            "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
            "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1"
        },
        {
            "r4rk1/pppq1ppp/2n1bn2/3p4/3P4/2N1BN2/PPPQ1PPP/R4RK1 w - - 0 1",
            "r4rk1/pppq1ppp/2n1bn2/3p4/3P4/2N1BN2/PPPQ1PPP/R4RK1 b - - 0 1"
        },
        {
            "6k1/5ppp/8/8/3N4/8/5PPP/R5K1 w - - 0 1",
            "r5k1/5ppp/8/3n4/8/8/5PPP/6K1 b - - 0 1"
        },
        {
            "4k3/4p3/8/8/8/8/3PP3/4K3 w - - 0 1",
            "4k3/3pp3/8/8/8/8/4P3/4K3 b - - 0 1"
        }
    };

    for (std::size_t i = 0; i < mirror_pairs.size(); ++i) {
        magician::Position a, b;
        if (!a.set_fen(mirror_pairs[i].first) || !b.set_fen(mirror_pairs[i].second)) {
            std::cerr << "[FAIL] Symmetry pair " << i << ": valid FEN rejected\n";
            ++failures;
            continue;
        }
        const magician::Score sa = magician::evaluate(a);
        const magician::Score sb = magician::evaluate(b);
        if (sa != sb) {
            std::cerr << "[FAIL] Symmetry pair " << i << ": sa=" << sa << " != sb=" << sb << '\n';
            ++failures;
        } else {
            std::cout << "[PASS] Symmetry pair " << i << ": " << sa << " == " << sb << '\n';
        }
    }

    // 2. Tapered phase monotonicity (opening > endgame, clamped [0, kMaxPhase]).
    {
        magician::Position opening, endgame;
        const bool ok = opening.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1") &&
                        endgame.set_fen("4k3/4p3/8/8/8/8/4P3/4K3 w - - 0 1");
        const int p_open = magician::compute_phase(opening);
        const int p_end = magician::compute_phase(endgame);
        check(ok && p_open == magician::kMaxPhase && p_end == 0 && p_open > p_end,
              "Phase monotonicity (opening == 24 > endgame == 0)");
    }

    // 3. Pawn-shield sensitivity in middlegame (intact > advanced > missing, equal material).
    {
        magician::Position intact, advanced, missing;
        const bool ok = intact.set_fen("r3q1k1/5ppp/8/8/8/8/5PPP/R3Q1K1 w - - 0 1") &&
                        advanced.set_fen("r3q1k1/5ppp/8/8/8/6P1/5P1P/R3Q1K1 w - - 0 1") &&
                        missing.set_fen("r3q1k1/5ppp/8/8/8/P7/5P1P/R3Q1K1 w - - 0 1");
        const magician::Score si = magician::evaluate(intact);
        const magician::Score sa = magician::evaluate(advanced);
        const magician::Score sm = magician::evaluate(missing);
        check(ok && si > sa && sa > sm,
              "Pawn-shield sensitivity (intact > advanced > missing)");
    }

    // 4. King-zone attacker sensitivity (more attackers near enemy king scores higher).
    {
        magician::Position low_atk, high_atk;
        // Compare same material: White Q+N vs Black K+3p (away vs targeting g7/f7/h7 ring).
        const bool ok = low_atk.set_fen("6k1/5ppp/8/8/8/8/NQ3PPP/6K1 w - - 0 1") &&
                        high_atk.set_fen("6k1/5ppp/8/6N1/8/6Q1/5PPP/6K1 w - - 0 1");
        const magician::Score sl = magician::evaluate(low_atk);
        const magician::Score sh = magician::evaluate(high_atk);
        check(ok && sh > sl, "King-zone attack sensitivity (focused attack > distant pieces)");
    }

    // 5. Rook open > semi-open > blocked file (equal material: move pawns between a/d files).
    {
        magician::Position open_f, semi_f, blocked_f;
        const bool ok = open_f.set_fen("6k1/p4ppp/8/8/8/8/P4PPP/3R2K1 w - - 0 1") &&
                        semi_f.set_fen("6k1/3p1ppp/8/8/8/8/P4PPP/3R2K1 w - - 0 1") &&
                        blocked_f.set_fen("6k1/3p1ppp/8/8/8/8/3P1PPP/3R2K1 w - - 0 1");
        const magician::Score so = magician::evaluate(open_f);
        const magician::Score ss = magician::evaluate(semi_f);
        const magician::Score sb = magician::evaluate(blocked_f);
        check(ok && so > ss && ss > sb,
              "Rook file control (open > semi-open > blocked)");
    }

    // 6. Mobility sensitivity (centralized knight > corner knight).
    {
        magician::Position corner_n, center_n;
        const bool ok = corner_n.set_fen("6k1/5ppp/8/8/8/8/5PPP/N5K1 w - - 0 1") &&
                        center_n.set_fen("6k1/5ppp/8/8/3N4/8/5PPP/6K1 w - - 0 1");
        check(ok && magician::evaluate(center_n) > magician::evaluate(corner_n),
              "Mobility & PST sensitivity (center knight > corner knight)");
    }

    // 7. Sacrificial initiative sanity (never rewards hanging a queen for nothing).
    {
        magician::Position with_q, no_q;
        const bool ok = with_q.set_fen("6k1/5ppp/8/8/8/6Q1/5PPP/6K1 w - - 0 1") &&
                        no_q.set_fen("6k1/5ppp/8/8/8/8/5PPP/6K1 w - - 0 1");
        const magician::Score sw = magician::evaluate(with_q);
        const magician::Score sn = magician::evaluate(no_q);
        check(ok && sw > sn + 700,
              "Sacrificial initiative sanity (keeping Q strictly beats missing Q)");
    }

    // 8. Static eval strictly bounded below mate scores (e7 pawn blocks check so FEN is legal).
    {
        magician::Position wild;
        const bool ok = wild.set_fen("4k3/4p3/8/8/8/8/QQQQQQQQ/4K3 w - - 0 1");
        const magician::Score s = magician::evaluate(wild);
        check(ok && std::abs(s) < magician::kScoreMate - magician::kMaxPly,
              "Eval score clamp strictly below mate bounds");
    }

    return failures == 0 ? 0 : 1;
}

} // namespace

int main() {
    const int rc = run_eval_suite();
    if (rc == 0) {
        std::cout << "ALL V1.3 EVAL TESTS PASSED.\n";
    }
    return rc;
}
