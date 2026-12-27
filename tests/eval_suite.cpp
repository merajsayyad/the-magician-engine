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
        const bool ok = intact.set_fen("r3q1k1/p4ppp/8/8/8/8/P4PPP/R3Q1K1 w - - 0 1") &&
                        advanced.set_fen("r3q1k1/p4ppp/8/8/8/6P1/P4P1P/R3Q1K1 w - - 0 1") &&
                        missing.set_fen("r3q1k1/p4ppp/8/8/8/PP6/5P1P/R3Q1K1 w - - 0 1");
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

    // 9. v2.0 Back-rank/luft non-linear penalty (boxed king vs. luft vs. R+Q battery on 2nd rank).
    {
        magician::Position with_luft, boxed_one_r, boxed_battery_2nd;
        const bool ok =
            with_luft.set_fen("6k1/5ppp/8/8/8/7P/r4PP1/4R1K1 w - - 0 1") &&
            boxed_one_r.set_fen("6k1/5ppp/8/8/8/8/r4PPP/4R1K1 w - - 0 1") &&
            boxed_battery_2nd.set_fen("6k1/5ppp/8/8/8/8/rq3PPP/6K1 w - - 0 1");
        const magician::Score sl = magician::evaluate(with_luft);
        const magician::Score sb = magician::evaluate(boxed_one_r);
        const magician::Score sbat = magician::evaluate(boxed_battery_2nd);
        check(ok && sl > sb && sb > sbat,
              "v2.0 Back-rank/luft penalty (luft > boxed > boxed vs R+Q 2nd-rank battery)");
    }

    // 10. v2.0 Steep passed-pawn scaling (defender's rank 4 -> 3 -> 2).
    {
        magician::Position r4, r3, r2;
        const bool ok =
            r4.set_fen("6k1/8/8/8/3p4/8/8/R5K1 w - - 0 1") &&
            r3.set_fen("6k1/8/8/8/8/3p4/8/R5K1 w - - 0 1") &&
            r2.set_fen("6k1/8/8/8/8/8/3p4/R5K1 w - - 0 1");
        const magician::Score s4 = magician::evaluate(r4);
        const magician::Score s3 = magician::evaluate(r3);
        const magician::Score s2 = magician::evaluate(r2);
        const int d43 = s4 - s3;
        const int d32 = s3 - s2;
        check(ok && s4 > s3 && s3 > s2 && d32 > d43,
              "v2.0 Steep enemy passed-pawn scaling (rank 4 -> 3 -> 2, accelerating)");
    }

    // 11. v2.0 Rook-behind-passed-pawn & king blockade sensitivity.
    {
        magician::Position no_rook_back, rook_back;
        const bool ok =
            no_rook_back.set_fen("7k/8/8/8/8/3p4/8/4r1K1 w - - 0 1") &&
            rook_back.set_fen("3r3k/8/8/8/8/3p4/8/6K1 w - - 0 1");
        check(ok && magician::evaluate(rook_back) < magician::evaluate(no_rook_back),
              "v2.0 Enemy rook behind passed pawn increases danger");
    }

    // 12. v2.0 Rook/king coordination + two-weakness conversion bonus.
    {
        magician::Position passive_r, active_r_k;
        const bool ok =
            passive_r.set_fen("6k1/p4p1p/8/8/8/8/P4PPP/1R4K1 w - - 0 1") &&
            active_r_k.set_fen("6k1/pR3p1p/8/8/4K3/8/P4PPP/8 w - - 0 1");
        check(ok && magician::evaluate(active_r_k) > magician::evaluate(passive_r),
              "v2.0 Rook+king coordination & two-weakness conversion bonus");
    }

    // 13. v2.0.1 Verified Sacrifice Discipline & LegacyDefense rollback toggle.
    {
        magician::Position blind_sac, boxed;
        // White down an exchange (~180 cp: Q+N vs Q+R) with Q+N near Black king.
        const bool ok =
            blind_sac.set_fen("r5k1/3q1ppp/8/6N1/8/6Q1/5PPP/6K1 w - - 0 1") &&
            boxed.set_fen("6k1/5ppp/8/8/8/8/rq3PPP/6K1 w - - 0 1");
        const magician::Score s_unverified = magician::evaluate(blind_sac, 25, false, true, false);
        const magician::Score s_verified   = magician::evaluate(blind_sac, 25, false, true, true);
        const magician::Score s_v201_def   = magician::evaluate(boxed, 25, false, true, false);
        const magician::Score s_v200_def   = magician::evaluate(boxed, 25, true, false, false);
        check(ok && s_verified > s_unverified,
              "v2.0.1 Verified Sacrifice Discipline (verified attack > unverified material dump)");
        check(ok && s_v201_def > s_v200_def,
              "v2.0.1 LegacyDefense rollback toggle (v2.0.1 milder than v2.0.0 penalty)");
    }

    return failures == 0 ? 0 : 1;
}

} // namespace

int main() {
    const int rc = run_eval_suite();
    if (rc == 0) {
        std::cout << "ALL V2.0.1 EVAL TESTS PASSED.\n";
    }
    return rc;
}
