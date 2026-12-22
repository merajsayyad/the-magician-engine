#pragma once

#include "eval.hpp"
#include "movegen.hpp"
#include "position.hpp"
#include "tt.hpp"
#include "types.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <vector>

namespace magician {

inline constexpr int kMaxExtensionsPerPath = 4;
inline constexpr std::int64_t kMaxMovetimeMs = 24LL * 60 * 60 * 1000; // 24h overflow guard

struct SearchLimits {
    int max_depth = 6;
    std::int64_t movetime_ms = 0; // 0 = no time limit
    std::atomic<bool>* stop = nullptr;
    TranspositionTable* tt = nullptr;
};

struct SearchInfo {
    int depth = 0;
    Score score = 0;
    std::uint64_t nodes = 0;
    std::int64_t elapsed_ms = 0;
    std::vector<Move> pv;
};

struct SearchResult {
    Move best_move{};
    Score score = kScoreZero;
    int depth = 0;
    std::uint64_t nodes = 0;
    std::vector<Move> pv;
};

namespace detail {

struct ScoredMove {
    Move move{};
    int score = 0;
};

inline int mvv_lva_score(const Position& pos, Move m) noexcept {
    int score = 0;
    if (m.is_promotion()) {
        score += 1000000 + kMaterialValue[static_cast<int>(m.promotion_type())].mg;
    }
    if (m.is_en_passant()) {
        score += 1000000 + kMaterialValue[0].mg * 10 - kMaterialValue[0].mg;
    } else if (m.is_capture()) {
        const Piece victim = pos.piece_on(m.to());
        const Piece attacker = pos.piece_on(m.from());
        if (victim != Piece::None && attacker != Piece::None) {
            score += 1000000 + kMaterialValue[static_cast<int>(piece_type(victim))].mg * 10
                             - kMaterialValue[static_cast<int>(piece_type(attacker))].mg;
        }
    }
    return score;
}

// Selection-pick best remaining move in place (zero heap, precomputed scores).
inline Move pick_next(std::array<ScoredMove, MoveList::kMaxMoves>& buf,
                      std::size_t count,
                      std::size_t idx) noexcept {
    std::size_t best = idx;
    for (std::size_t i = idx + 1; i < count; ++i) {
        if (buf[i].score > buf[best].score) {
            best = i;
        }
    }
    if (best != idx) {
        std::swap(buf[idx], buf[best]);
    }
    return buf[idx].move;
}

inline bool is_mate_score(Score s) noexcept {
    return s >= kScoreMate - kMaxPly || s <= -kScoreMate + kMaxPly;
}

inline int mate_distance_plies(Score s) noexcept {
    return (s > 0) ? (kScoreMate - s) : (kScoreMate + s);
}

inline int mate_in_moves(Score s) noexcept {
    const int plies = mate_distance_plies(s);
    const int moves = (plies + 1) / 2;
    return (s > 0) ? moves : -moves;
}

} // namespace detail

class Searcher {
public:
    using InfoCallback = std::function<void(const SearchInfo&)>;

    SearchResult search(Position& pos, const SearchLimits& limits, const InfoCallback& on_info = nullptr) {
        nodes_ = 0;
        stopped_ = false;
        limits_ = limits;
        tt_ = limits.tt;
        start_time_ = std::chrono::steady_clock::now();
        use_deadline_ = (limits.movetime_ms > 0);
        if (use_deadline_) {
            const std::int64_t clamped_ms = std::min(limits.movetime_ms, kMaxMovetimeMs);
            deadline_ = start_time_ + std::chrono::milliseconds(clamped_ms);
        }

        if (tt_) {
            tt_->new_search();
        }

        for (auto& row : pv_table_) {
            row.fill(Move{});
        }
        pv_length_.fill(0);
        for (auto& slot : killers_) {
            slot.fill(Move{});
        }
        for (auto& c : history_) {
            for (auto& f : c) {
                f.fill(0);
            }
        }

        SearchResult result{};
        MoveList root_list;
        generate_legal_moves(pos, root_list);
        if (root_list.empty()) {
            result.score = pos.in_check(pos.side_to_move()) ? mated_in(0) : kScoreZero;
            return result;
        }

        // Fallback in case search aborts before completing depth 1.
        result.best_move = root_list[0];

        if (check_stop()) {
            result.nodes = 0;
            return result;
        }

        const int target_depth = std::clamp(limits.max_depth, 1, kMaxPly - 2);
        Move prev_best{};

        for (int depth = 1; depth <= target_depth; ++depth) {
            const Score score = negamax(pos, depth, 0, -kScoreInf, kScoreInf, 0, prev_best);
            if (stopped_) {
                break;
            }

            result.depth = depth;
            result.score = score;
            result.nodes = nodes_;
            result.pv.clear();
            const int len = pv_length_[0];
            result.pv.reserve(static_cast<std::size_t>(len));
            for (int i = 0; i < len; ++i) {
                result.pv.push_back(pv_table_[0][static_cast<std::size_t>(i)]);
            }
            if (!result.pv.empty()) {
                result.best_move = result.pv[0];
                prev_best = result.best_move;
            }

            if (on_info) {
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start_time_).count();
                on_info(SearchInfo{depth, score, nodes_, elapsed, result.pv});
            }

            // Early exit if a forced mate is proven within the current depth.
            if (detail::is_mate_score(score) && detail::mate_distance_plies(score) <= depth) {
                break;
            }

            if (check_stop()) {
                break;
            }
        }

        result.nodes = nodes_;
        return result;
    }

private:
    void record_pv(int ply, Move best) noexcept {
        const auto p = static_cast<std::size_t>(ply);
        const int child_len = pv_length_[p + 1];
        pv_table_[p][0] = best;
        const int copy_len = std::min(child_len, kMaxPly - ply - 1);
        for (int i = 0; i < copy_len; ++i) {
            pv_table_[p][static_cast<std::size_t>(i + 1)] =
                pv_table_[p + 1][static_cast<std::size_t>(i)];
        }
        pv_length_[p] = copy_len + 1;
    }

    int score_move(const Position& pos, Move m, int ply, Move tt_move) const noexcept {
        if (!tt_move.is_null() && m == tt_move) {
            return 2000000;
        }
        if (m.is_capture() || m.is_promotion()) {
            return detail::mvv_lva_score(pos, m);
        }
        const auto p = static_cast<std::size_t>(ply);
        if (m == killers_[p][0]) {
            return 900000;
        }
        if (m == killers_[p][1]) {
            return 800000;
        }
        const auto c = static_cast<std::size_t>(color_index(pos.side_to_move()));
        return history_[c][static_cast<std::size_t>(sq_index(m.from()))]
                       [static_cast<std::size_t>(sq_index(m.to()))];
    }

    void update_quiet_heuristics(Color us, Move m, int ply, int depth) noexcept {
        const auto p = static_cast<std::size_t>(ply);
        if (!(killers_[p][0] == m)) {
            killers_[p][1] = killers_[p][0];
            killers_[p][0] = m;
        }
        const auto c = static_cast<std::size_t>(color_index(us));
        int& h = history_[c][static_cast<std::size_t>(sq_index(m.from()))]
                        [static_cast<std::size_t>(sq_index(m.to()))];
        h = std::min(h + depth * depth, 700000);
    }

    bool check_stop() noexcept {
        if (stopped_) {
            return true;
        }
        if (limits_.stop && limits_.stop->load(std::memory_order_relaxed)) {
            stopped_ = true;
            return true;
        }
        if (use_deadline_ && std::chrono::steady_clock::now() >= deadline_) {
            stopped_ = true;
            return true;
        }
        return false;
    }

    bool poll_stop() noexcept {
        if ((nodes_ & 1023ULL) == 0ULL) {
            return check_stop();
        }
        return stopped_;
    }

    Score qsearch(Position& pos, int ply, int qdepth, Score alpha, Score beta) noexcept {
        pv_length_[static_cast<std::size_t>(ply)] = 0;

        ++nodes_;
        if (poll_stop()) {
            return kScoreZero;
        }

        if (ply >= kMaxPly - 1) {
            return evaluate(pos);
        }

        const bool in_chk = pos.in_check(pos.side_to_move());
        if (!in_chk) {
            const Score stand_pat = evaluate(pos);
            if (stand_pat >= beta) {
                return beta;
            }
            if (stand_pat > alpha) {
                alpha = stand_pat;
            }
        }

        MoveList all_moves;
        generate_legal_moves(pos, all_moves);
        if (all_moves.empty()) {
            return in_chk ? mated_in(ply) : kScoreZero;
        }

        std::array<detail::ScoredMove, MoveList::kMaxMoves> tactical;
        std::size_t tactical_count = 0;
        StateInfo st{};

        for (const Move m : all_moves) {
            if (in_chk || m.is_capture() || m.is_promotion()) {
                tactical[tactical_count++] = detail::ScoredMove{m, detail::mvv_lva_score(pos, m)};
            } else if (qdepth == 0) {
                // Allow bounded forcing checks at the first qsearch ply.
                pos.make_move(m, st);
                const bool gives_check = pos.in_check(pos.side_to_move());
                pos.unmake_move(m, st);
                if (gives_check) {
                    tactical[tactical_count++] = detail::ScoredMove{m, 500000};
                }
            }
        }

        for (std::size_t i = 0; i < tactical_count; ++i) {
            const Move m = detail::pick_next(tactical, tactical_count, i);
            pos.make_move(m, st);
            const Score score = -qsearch(pos, ply + 1, qdepth + 1, -beta, -alpha);
            pos.unmake_move(m, st);

            if (stopped_) {
                return kScoreZero;
            }
            if (score >= beta) {
                return beta;
            }
            if (score > alpha) {
                alpha = score;
                record_pv(ply, m);
            }
        }

        return alpha;
    }

    Score negamax(Position& pos, int depth, int ply, Score alpha, Score beta,
                  int ext_count, Move hint = Move{}) noexcept {
        pv_length_[static_cast<std::size_t>(ply)] = 0;

        if (ply > 0 && poll_stop()) {
            return kScoreZero;
        }

        if (ply >= kMaxPly - 1) {
            return evaluate(pos);
        }

        const Color us = pos.side_to_move();
        const bool in_chk = pos.in_check(us);
        if (depth <= 0 && !in_chk) {
            return qsearch(pos, ply, 0, alpha, beta);
        }

        const Score orig_alpha = alpha;
        const bool is_pv = (beta - alpha > 1);
        Move tt_move = hint;
        std::uint64_t key = 0;

        ++nodes_;

        if (tt_) {
            key = zobrist::compute(pos);
            TTEntry tte{};
            if (tt_->probe(key, tte)) {
                if (tt_move.is_null()) {
                    tt_move = tte.best_move;
                }
                if (ply > 0 && !is_pv && tte.depth >= depth) {
                    const Score tt_score = score_from_tt(tte.score, ply);
                    if (tte.bound == TTBound::Exact) {
                        return tt_score;
                    }
                    if (tte.bound == TTBound::Lower && tt_score >= beta) {
                        return tt_score;
                    }
                    if (tte.bound == TTBound::Upper && tt_score <= alpha) {
                        return tt_score;
                    }
                }
            }
        }

        MoveList list;
        generate_legal_moves(pos, list);
        if (list.empty()) {
            return in_chk ? mated_in(ply) : kScoreZero;
        }

        std::array<detail::ScoredMove, MoveList::kMaxMoves> ordered;
        const std::size_t count = list.size();
        for (std::size_t i = 0; i < count; ++i) {
            const Move m = list[i];
            ordered[i] = detail::ScoredMove{m, score_move(pos, m, ply, tt_move)};
        }

        const Bitboard enemy_king_ring = detail::king_zone_bb(pos.king_square(~us));
        const int base_next_depth = (depth <= 0) ? 0 : (depth - 1);
        StateInfo st{};
        Score best_score = -kScoreInf;
        Move best_move{};

        for (std::size_t i = 0; i < count; ++i) {
            const Move m = detail::pick_next(ordered, count, i);
            pos.make_move(m, st);

            // Strictly bounded +1 ply selective extension for forcing King-hunt moves.
            int ext = 0;
            if (depth <= 3 && ext_count < kMaxExtensionsPerPath) {
                const bool gives_check = pos.in_check(pos.side_to_move());
                const bool king_zone_capture = m.is_capture() && (square_bb(m.to()) & enemy_king_ring);
                if (gives_check || king_zone_capture) {
                    ext = 1;
                }
            }

            const Score score = -negamax(
                pos, base_next_depth + ext, ply + 1, -beta, -alpha, ext_count + ext);
            pos.unmake_move(m, st);

            if (stopped_) {
                return kScoreZero;
            }

            if (score > best_score) {
                best_score = score;
                best_move = m;
                if (score > alpha) {
                    alpha = score;
                    record_pv(ply, m);
                }
            }

            if (alpha >= beta) {
                if (!m.is_capture() && !m.is_promotion()) {
                    update_quiet_heuristics(us, m, ply, std::max(1, depth));
                }
                break;
            }
        }

        if (tt_ && !stopped_) {
            TTBound bound = TTBound::Exact;
            if (best_score <= orig_alpha) {
                bound = TTBound::Upper;
            } else if (best_score >= beta) {
                bound = TTBound::Lower;
            }
            tt_->store(key, best_score, best_move, depth, bound, ply);
        }

        return best_score;
    }

    std::uint64_t nodes_ = 0;
    bool stopped_ = false;
    bool use_deadline_ = false;
    SearchLimits limits_{};
    TranspositionTable* tt_ = nullptr;
    std::chrono::steady_clock::time_point start_time_{};
    std::chrono::steady_clock::time_point deadline_{};
    std::array<std::array<Move, kMaxPly>, kMaxPly> pv_table_{};
    std::array<int, kMaxPly> pv_length_{};
    std::array<std::array<Move, 2>, kMaxPly> killers_{};
    std::array<std::array<std::array<int, kSquareCount>, kSquareCount>, kColorCount> history_{};
};

} // namespace magician
