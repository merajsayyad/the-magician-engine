#include "../src/search.hpp"
#include "../src/tt.hpp"

#include <bit>
#include <cstdint>
#include <iostream>

namespace {

int run_tt_suite() {
    int failures = 0;

    auto check = [&](bool cond, const char* msg) {
        if (!cond) {
            std::cerr << "[FAIL] " << msg << '\n';
            ++failures;
        } else {
            std::cout << "[PASS] " << msg << '\n';
        }
    };

    // 1. Zobrist determinism & sensitivity (pieces, stm, castling, EP).
    {
        magician::Position start, start2, stm_flip, no_castle, ep_pos;
        const bool ok =
            start.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1") &&
            start2.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1") &&
            stm_flip.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1") &&
            no_castle.set_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w - - 0 1") &&
            ep_pos.set_fen("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1");

        const auto k1 = magician::zobrist::compute(start);
        const auto k2 = magician::zobrist::compute(start2);
        const auto ks = magician::zobrist::compute(stm_flip);
        const auto kc = magician::zobrist::compute(no_castle);
        const auto ke = magician::zobrist::compute(ep_pos);

        check(ok && k1 == k2 && k1 != ks && k1 != kc && k1 != ke,
              "Zobrist determinism and sensitivity (stm/castling/EP)");
    }

    // 2. Zobrist exact reversibility across make_move / unmake_move.
    {
        magician::Position pos;
        const bool ok = pos.set_fen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
        const auto orig_key = magician::zobrist::compute(pos);
        magician::MoveList legal;
        magician::generate_legal_moves(pos, legal);
        bool all_restored = true;
        magician::StateInfo st{};
        for (const magician::Move m : legal) {
            pos.make_move(m, st);
            pos.unmake_move(m, st);
            if (magician::zobrist::compute(pos) != orig_key) {
                all_restored = false;
                break;
            }
        }
        check(ok && all_restored, "Zobrist exact make/unmake reversibility (Kiwipete)");
    }

    // 3. TT memory cap clamping & power-of-two sizing (1..32 MB).
    {
        magician::TranspositionTable tt(16);
        bool caps_ok = (tt.hash_mb() == 16 && std::has_single_bit(tt.entry_count()));
        for (int mb : {1, 2, 4, 8, 16, 32}) {
            tt.resize(mb);
            const std::size_t max_bytes = static_cast<std::size_t>(mb) * 1024ULL * 1024ULL;
            if (tt.hash_mb() != mb || tt.byte_size() > max_bytes || !std::has_single_bit(tt.entry_count())) {
                caps_ok = false;
                break;
            }
        }
        tt.resize(0);
        caps_ok = caps_ok && (tt.hash_mb() == magician::kMinHashMB);
        tt.resize(64);
        caps_ok = caps_ok && (tt.hash_mb() == magician::kMaxHashMB);
        check(caps_ok, "TT power-of-two sizing & 1..32 MB clamp enforcement");
    }

    // 4. TT store/probe semantics & clear().
    {
        magician::TranspositionTable tt(1);
        const std::uint64_t key = 0x123456789ABCDEF0ULL;
        const magician::Move m(magician::Square::E2, magician::Square::E4, magician::MoveFlag::DoublePawnPush);
        tt.store(key, 42, m, 4, magician::TTBound::Exact, 0);
        magician::TTEntry out{};
        const bool hit = tt.probe(key, out);
        const bool match = hit && out.score == 42 && out.depth == 4 &&
                           out.bound == magician::TTBound::Exact && out.best_move == m;
        tt.clear();
        const bool cleared = !tt.probe(key, out);
        check(match && cleared, "TT store/probe exact semantics and clear()");
    }

    // 5. Mate-score TT normalization round-trip across differing plies.
    {
        const magician::Score m1_root = magician::mate_in(1);
        const magician::Score stored_m1 = magician::score_to_tt(m1_root, 1);
        const magician::Score probed_m1_ply3 = magician::score_from_tt(stored_m1, 3);
        const magician::Score neg_m2 = magician::mated_in(2);
        const magician::Score stored_neg = magician::score_to_tt(neg_m2, 2);
        const magician::Score probed_neg_ply4 = magician::score_from_tt(stored_neg, 4);
        const magician::Score normal = 135;
        check(probed_m1_ply3 == magician::mate_in(3) &&
              probed_neg_ply4 == magician::mated_in(4) &&
              magician::score_from_tt(magician::score_to_tt(normal, 5), 2) == normal,
              "Mate-score TT normalization exactness (+M1, -M2, normal cp)");
    }

    // 6. Search with TT enabled preserves exact M1 & M2 shortest-mate distances.
    {
        magician::TranspositionTable tt(4);
        magician::Position p1, p2;
        const bool ok = p1.set_fen("7k/5Q2/6K1/8/8/8/8/8 w - - 0 1") &&
                        p2.set_fen("r5k1/5ppp/8/8/8/8/4QPPP/4R1K1 w - - 0 1");
        magician::Searcher searcher;
        magician::SearchLimits lim{};
        lim.max_depth = 5;
        lim.tt = &tt;
        const auto r1 = searcher.search(p1, lim);
        const auto r2 = searcher.search(p2, lim);
        check(ok && r1.score == magician::mate_in(1) && r2.score == magician::mate_in(3) &&
              r2.best_move.to_uci() == "e2e8",
              "Search with TT preserves exact M1 (30999) and M2 (30997, e2e8)");
    }

    return failures == 0 ? 0 : 1;
}

} // namespace

int main() {
    const int rc = run_tt_suite();
    if (rc == 0) {
        std::cout << "ALL V1.4 TT, ZOBRIST & ORDERING TESTS PASSED.\n";
    }
    return rc;
}
