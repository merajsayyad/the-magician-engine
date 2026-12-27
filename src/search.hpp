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
    int max_depth = kDefaultTargetDepth;
    std::int64_t movetime_ms = 0; // 0 = no time limit
    int multi_pv = kDefaultMultiPV;
    int contempt_cp = kDefaultContemptCp;
    int chaos = kDefaultChaos;
    bool legacy_defense = false;
    bool verified_sacrifice = true;
    std::atomic<bool>* stop = nullptr;
    TranspositionTable* tt = nullptr;
    std::vector<std::uint64_t> repetition_history;
};

struct SearchInfo {
    int depth = 0;
    Score score = 0;
    std::uint64_t nodes = 0;
    std::int64_t elapsed_ms = 0;
    std::vector<Move> pv;
    int multipv_index = 1;
};

struct SearchResult {
    Move best_move{};
    Score score = kScoreZero;
    int depth = 0;
    std::uint64_t nodes = 0;
    std::vector<Move> pv;
    std::vector<std::vector<Move>> multipv_pvs;
    std::vector<Score> multipv_scores;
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
        const int requested_mpv = std::clamp(limits.multi_pv, kMinMultiPV, kMaxMultiPV);
        const int num_pv = static_cast<int>(std::min<std::size_t>(
            static_cast<std::size_t>(requested_mpv), root_list.size()));
        root_color_ = pos.side_to_move();
        contempt_cp_ = std::clamp(limits.contempt_cp, kMinContemptCp, kMaxContemptCp);
        chaos_ = std::clamp(limits.chaos, kMinChaos, kMaxChaos);
        legacy_defense_ = limits.legacy_defense;
        verified_sacrifice_ = limits.verified_sacrifice;
        history_keys_.clear();
        history_keys_.reserve(limits.repetition_history.size() + kMaxPly + 4);
        for (const std::uint64_t h : limits.repetition_history) {
            history_keys_.push_back(h);
        }
        const std::uint64_t root_key = zobrist::compute(pos);
        if (history_keys_.empty() || history_keys_.back() != root_key) {
            history_keys_.push_back(root_key);
        }
        std::vector<Move> prev_pv_moves;
        prev_pv_moves.reserve(static_cast<std::size_t>(num_pv));

        for (int depth = 1; depth <= target_depth; ++depth) {
            excluded_root_.clear();
            std::vector<std::vector<Move>> depth_pvs;
            std::vector<Score> depth_scores;
            depth_pvs.reserve(static_cast<std::size_t>(num_pv));
            depth_scores.reserve(static_cast<std::size_t>(num_pv));
            bool aborted_depth = false;

            for (int pv_idx = 0; pv_idx < num_pv; ++pv_idx) {
                const Move hint = (static_cast<std::size_t>(pv_idx) < prev_pv_moves.size())
                    ? prev_pv_moves[static_cast<std::size_t>(pv_idx)]
                    : Move{};
                const Score score = negamax(pos, depth, 0, -kScoreInf, kScoreInf, 0, hint);
                if (stopped_) {
                    aborted_depth = true;
                    break;
                }

                std::vector<Move> line;
                const int len = pv_length_[0];
                line.reserve(static_cast<std::size_t>(len));
                for (int i = 0; i < len; ++i) {
                    line.push_back(pv_table_[0][static_cast<std::size_t>(i)]);
                }
                if (line.empty()) {
                    break;
                }

                excluded_root_.push_back(line[0]);
                depth_pvs.push_back(line);
                depth_scores.push_back(score);

                if (pv_idx == 0) {
                    result.depth = depth;
                    result.score = score;
                    result.nodes = nodes_;
                    result.pv = line;
                    result.best_move = line[0];
                }

                if (on_info) {
                    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - start_time_).count();
                    on_info(SearchInfo{depth, score, nodes_, elapsed, line, pv_idx + 1});
                }
            }

            if (aborted_depth) {
                break;
            }

            if (!depth_pvs.empty()) {
                // Re-sort MultiPV lines by descending score after each completed depth
                // to prevent inverted rankings under LMR/TT instability.
                std::vector<std::size_t> order(depth_pvs.size());
                for (std::size_t k = 0; k < order.size(); ++k) {
                    order[k] = k;
                }
                std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
                    return depth_scores[a] > depth_scores[b];
                });

                std::vector<std::vector<Move>> sorted_pvs;
                std::vector<Score> sorted_scores;
                sorted_pvs.reserve(order.size());
                sorted_scores.reserve(order.size());
                for (const std::size_t idx : order) {
                    sorted_pvs.push_back(depth_pvs[idx]);
                    sorted_scores.push_back(depth_scores[idx]);
                }

                result.multipv_pvs = sorted_pvs;
                result.multipv_scores = sorted_scores;
                result.best_move = sorted_pvs[0][0];
                result.score = sorted_scores[0];
                result.pv = sorted_pvs[0];
                result.depth = depth;
                prev_pv_moves.clear();
                for (const auto& line : sorted_pvs) {
                    if (!line.empty()) {
                        prev_pv_moves.push_back(line[0]);
                    }
                }
            }

            // Early exit when single-PV forced mate is proven within current depth.
            if (num_pv == 1 &&
                detail::is_mate_score(result.score) &&
                detail::mate_distance_plies(result.score) <= depth) {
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
            return evaluate(pos, chaos_, legacy_defense_, verified_sacrifice_, false);
        }

        const bool in_chk = pos.in_check(pos.side_to_move());
        MoveList all_moves;
        generate_legal_moves(pos, all_moves);
        if (all_moves.empty()) {
            return in_chk ? mated_in(ply) : kScoreZero;
        }

        // Verified Sacrifice Discipline: check whether forcing checks/captures exist
        // in king zone when side to move is considering a leaf sacrifice.
        bool tactical_verified = false;
        std::array<detail::ScoredMove, MoveList::kMaxMoves> tactical;
        std::size_t tactical_count = 0;
        StateInfo st{};
        const Bitboard enemy_king_ring = detail::king_zone_bb(pos.king_square(~pos.side_to_move()));

        for (const Move m : all_moves) {
            if (in_chk || m.is_capture() || m.is_promotion()) {
                if (m.is_capture() && (square_bb(m.to()) & enemy_king_ring)) {
                    tactical_verified = true;
                }
                tactical[tactical_count++] = detail::ScoredMove{m, detail::mvv_lva_score(pos, m)};
            } else if (qdepth == 0) {
                // Allow bounded forcing checks at the first qsearch ply.
                pos.make_move(m, st);
                const bool gives_check = pos.in_check(pos.side_to_move());
                pos.unmake_move(m, st);
                if (gives_check) {
                    tactical_verified = true;
                    tactical[tactical_count++] = detail::ScoredMove{m, 500000};
                }
            }
        }

        if (!in_chk) {
            const Score stand_pat = evaluate(pos, chaos_, legacy_defense_, verified_sacrifice_, tactical_verified);
            if (stand_pat >= beta) {
                return beta;
            }
            if (stand_pat > alpha) {
                alpha = stand_pat;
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

    Score draw_score(Color us) const noexcept {
        const int effective_contempt = std::clamp(contempt_cp_ + (chaos_ / 5), -60, 60);
        return (us == root_color_) ? static_cast<Score>(-effective_contempt)
                                   : static_cast<Score>(effective_contempt);
    }

    // Asymmetric repetition handling:
    // - legacy_defense == true (v2.0.0 rollback): harsh +18 penalty (up to -90 cp).
    // - legacy_defense == false (v2.0.1 restored Magician): milder +6 penalty (capped [-65, 65])
    //   with emergency draw incentive when clearly worse (root_eval <= -95).
    Score repetition_score(const Position& pos, Color us) const noexcept {
        const Score stm_eval = evaluate(pos, chaos_, legacy_defense_, verified_sacrifice_, false);
        const Score root_eval = (us == root_color_) ? stm_eval : -stm_eval;
        const int effective_contempt = std::clamp(contempt_cp_ + (chaos_ / 5), -60, 60);

        Score root_draw = 0;
        if (legacy_defense_) {
            if (root_eval <= -120) {
                root_draw = 10;
            } else if (root_eval >= -25) {
                root_draw = -static_cast<Score>(std::clamp(effective_contempt + 18, -90, 90));
            } else {
                root_draw = -static_cast<Score>(std::clamp(effective_contempt, -60, 60));
            }
        } else {
            if (root_eval <= -95) {
                root_draw = 0; // Neutral emergency draw when clearly worse.
            } else if (root_eval >= 0) {
                root_draw = -static_cast<Score>(std::clamp(effective_contempt + 6, -65, 65));
            } else {
                root_draw = -static_cast<Score>(std::clamp(effective_contempt / 2, -30, 30));
            }
        }
        return (us == root_color_) ? root_draw : -root_draw;
    }

    bool is_repetition(std::uint64_t key, int halfmove_clock) const noexcept {
        if (history_keys_.size() < 5 || halfmove_clock < 4) {
            return false;
        }
        const std::size_t n = history_keys_.size();
        const std::size_t max_back = std::min<std::size_t>(static_cast<std::size_t>(halfmove_clock), n - 1);
        for (std::size_t back = 4; back <= max_back; back += 2) {
            if (history_keys_[n - 1 - back] == key) {
                return true;
            }
        }
        return false;
    }

    bool is_excluded_root(Move m) const noexcept {
        for (const Move ex : excluded_root_) {
            if (ex == m) {
                return true;
            }
        }
        return false;
    }

    Score negamax(Position& pos, int depth, int ply, Score alpha, Score beta,
                  int ext_count, Move hint = Move{}) noexcept {
        pv_length_[static_cast<std::size_t>(ply)] = 0;

        if (ply > 0 && poll_stop()) {
            return kScoreZero;
        }

        if (ply >= kMaxPly - 1) {
            return evaluate(pos, chaos_, legacy_defense_, verified_sacrifice_, false);
        }

        const Color us = pos.side_to_move();
        const bool in_chk = pos.in_check(us);
        if (depth <= 0 && !in_chk) {
            return qsearch(pos, ply, 0, alpha, beta);
        }

        const Score orig_alpha = alpha;
        const bool is_pv = (beta - alpha > 1);
        const bool use_tt = (tt_ != nullptr) && !(ply == 0 && !excluded_root_.empty());
        Move tt_move = hint;
        const std::uint64_t key = zobrist::compute(pos);

        ++nodes_;

        // Detect repetition on non-root nodes using asymmetric draw scoring.
        if (ply > 0 && is_repetition(key, pos.halfmove_clock())) {
            return repetition_score(pos, us);
        }

        if (use_tt) {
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
            if (in_chk) {
                return mated_in(ply);
            }
            return (ply == 0) ? kScoreZero : draw_score(us);
        }

        std::array<detail::ScoredMove, MoveList::kMaxMoves> ordered;
        std::size_t count = 0;
        for (const Move m : list) {
            if (ply == 0 && is_excluded_root(m)) {
                continue;
            }
            ordered[count++] = detail::ScoredMove{m, score_move(pos, m, ply, tt_move)};
        }

        if (count == 0) {
            return kScoreZero;
        }

        const Bitboard enemy_king_ring = detail::king_zone_bb(pos.king_square(~us));
        const int base_next_depth = (depth <= 0) ? 0 : (depth - 1);
        StateInfo st{};
        Score best_score = -kScoreInf;
        Move best_move{};

        for (std::size_t i = 0; i < count; ++i) {
            const Move m = detail::pick_next(ordered, count, i);
            pos.make_move(m, st);
            history_keys_.push_back(zobrist::compute(pos));

            const bool gives_check = pos.in_check(pos.side_to_move());
            const bool king_zone_capture = m.is_capture() && (square_bb(m.to()) & enemy_king_ring);
            const bool king_zone_quiet = !m.is_capture() && (square_bb(m.to()) & enemy_king_ring);

            // Strictly bounded +1 ply selective extension for forcing King-hunt moves.
            int ext = 0;
            if (depth <= 3 && ext_count < kMaxExtensionsPerPath && (gives_check || king_zone_capture)) {
                ext = 1;
            }

            // Cautious LMR: skip PV nodes, checks, captures, promotions, king-zone threats, killers/TT.
            int reduction = 0;
            const auto p = static_cast<std::size_t>(ply);
            const bool is_killer = (m == killers_[p][0] || m == killers_[p][1]);
            if (ply > 0 && depth >= 3 && i >= 4 && !is_pv && !in_chk && !gives_check &&
                !m.is_capture() && !m.is_promotion() && !king_zone_quiet && !is_killer &&
                !(m == tt_move)) {
                reduction = (depth >= 6 && i >= 10) ? 2 : 1;
            }

            Score score = 0;
            if (reduction > 0) {
                const int reduced_depth = std::max(1, base_next_depth + ext - reduction);
                score = -negamax(pos, reduced_depth, ply + 1, -alpha - 1, -alpha, ext_count + ext);
                if (!stopped_ && score > alpha) {
                    // Full-depth re-search if a quiet move unexpectedly beats alpha.
                    score = -negamax(pos, base_next_depth + ext, ply + 1, -beta, -alpha, ext_count + ext);
                }
            } else {
                score = -negamax(pos, base_next_depth + ext, ply + 1, -beta, -alpha, ext_count + ext);
            }
            history_keys_.pop_back();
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

        if (use_tt && !stopped_) {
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
    Color root_color_ = Color::White;
    int contempt_cp_ = kDefaultContemptCp;
    int chaos_ = kDefaultChaos;
    bool legacy_defense_ = false;
    bool verified_sacrifice_ = true;
    std::vector<Move> excluded_root_;
    std::vector<std::uint64_t> history_keys_;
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
