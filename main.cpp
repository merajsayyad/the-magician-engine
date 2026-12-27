#include "src/movegen.hpp"
#include "src/position.hpp"
#include "src/search.hpp"
#include "src/tt.hpp"
#include "src/types.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace {

constexpr std::string_view kStartposFen =
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

bool parse_strict_int(std::string_view token, int& out_value) noexcept {
    if (token.empty()) {
        return false;
    }
    int parsed = 0;
    const char* begin = token.data();
    const char* end = begin + token.size();
    const auto [ptr, ec] = std::from_chars(begin, end, parsed);
    if (ec != std::errc{} || ptr != end) {
        return false;
    }
    out_value = parsed;
    return true;
}

bool parse_strict_i64(std::string_view token, std::int64_t& out_value) noexcept {
    if (token.empty()) {
        return false;
    }
    std::int64_t parsed = 0;
    const char* begin = token.data();
    const char* end = begin + token.size();
    const auto [ptr, ec] = std::from_chars(begin, end, parsed);
    if (ec != std::errc{} || ptr != end) {
        return false;
    }
    out_value = parsed;
    return true;
}

void stop_worker(std::atomic<bool>& stop_flag, std::thread& worker) {
    stop_flag.store(true, std::memory_order_relaxed);
    if (worker.joinable()) {
        worker.join();
    }
}

void handle_setoption(std::istringstream& iss,
                      magician::EngineConfig& config,
                      magician::TranspositionTable& tt,
                      std::atomic<bool>& stop_flag,
                      std::thread& worker) {
    std::string token;
    if (!(iss >> token) || token != "name") {
        return;
    }

    std::string name;
    while (iss >> token && token != "value") {
        if (!name.empty()) {
            name += ' ';
        }
        name += token;
    }

    if (token != "value") {
        return;
    }

    std::string value_str;
    if (!(iss >> value_str)) {
        return;
    }

    std::string extra;
    if (iss >> extra) {
        return;
    }

    if (name == "LegacyDefense" || name == "VerifiedSacrifice") {
        bool flag = false;
        if (value_str == "true" || value_str == "1") {
            flag = true;
        } else if (value_str == "false" || value_str == "0") {
            flag = false;
        } else {
            return;
        }
        stop_worker(stop_flag, worker);
        if (name == "LegacyDefense") {
            config.legacy_defense = flag;
        } else {
            config.verified_sacrifice = flag;
        }
        return;
    }

    int requested = 0;
    if (!parse_strict_int(value_str, requested)) {
        return;
    }

    stop_worker(stop_flag, worker);
    if (name == "Hash") {
        config.hash_mb = std::clamp(
            requested,
            magician::kMinHashMB,
            magician::kMaxHashMB
        );
        tt.resize(config.hash_mb);
    } else if (name == "MultiPV") {
        config.multi_pv = std::clamp(
            requested,
            magician::kMinMultiPV,
            magician::kMaxMultiPV
        );
    } else if (name == "Contempt") {
        config.contempt_cp = std::clamp(
            requested,
            magician::kMinContemptCp,
            magician::kMaxContemptCp
        );
    } else if (name == "Chaos") {
        config.chaos = std::clamp(
            requested,
            magician::kMinChaos,
            magician::kMaxChaos
        );
    }
}

bool apply_uci_move(magician::Position& pos, std::string_view uci_move) {
    magician::MoveList legal;
    magician::generate_legal_moves(pos, legal);
    magician::StateInfo st{};
    for (const magician::Move m : legal) {
        if (m.to_uci() == uci_move) {
            pos.make_move(m, st);
            return true;
        }
    }
    return false;
}

void handle_position(std::istringstream& iss,
                     magician::Position& pos,
                     std::vector<std::uint64_t>& history_keys,
                     std::uint64_t& last_root_key,
                     magician::TranspositionTable& tt) {
    std::string token;
    if (!(iss >> token)) {
        return;
    }

    magician::Position next;
    std::vector<std::uint64_t> next_history;
    if (token == "startpos") {
        if (!next.set_fen(kStartposFen)) {
            return;
        }
        if (iss >> token && token != "moves") {
            return;
        }
    } else if (token == "fen") {
        std::string fen;
        while (iss >> token && token != "moves") {
            if (!fen.empty()) {
                fen += ' ';
            }
            fen += token;
        }
        if (!next.set_fen(fen)) {
            return;
        }
    } else {
        return;
    }

    const std::uint64_t root_key = magician::zobrist::compute(next);
    if (root_key != last_root_key) {
        // Clean stale TT entries when jumping to a distinct/unique root FEN.
        tt.clear();
        last_root_key = root_key;
    }
    next_history.push_back(root_key);

    if (token == "moves") {
        std::string move_str;
        while (iss >> move_str) {
            if (!apply_uci_move(next, move_str)) {
                return;
            }
            next_history.push_back(magician::zobrist::compute(next));
        }
    }

    pos = next;
    history_keys = std::move(next_history);
}

void print_uci_id(std::mutex& io_mutex) {
    std::lock_guard<std::mutex> lock(io_mutex);
    std::cout << "id name " << magician::kEngineName << ' '
              << magician::kEngineVersion << '\n'
              << "id author " << magician::kEngineAuthor << '\n'
              << "option name Hash type spin default "
              << magician::kDefaultHashMB
              << " min " << magician::kMinHashMB
              << " max " << magician::kMaxHashMB << '\n'
              << "option name MultiPV type spin default "
              << magician::kDefaultMultiPV
              << " min " << magician::kMinMultiPV
              << " max " << magician::kMaxMultiPV << '\n'
              << "option name Contempt type spin default "
              << magician::kDefaultContemptCp
              << " min " << magician::kMinContemptCp
              << " max " << magician::kMaxContemptCp << '\n'
              << "option name Chaos type spin default "
              << magician::kDefaultChaos
              << " min " << magician::kMinChaos
              << " max " << magician::kMaxChaos << '\n'
              << "option name LegacyDefense type check default false\n"
              << "option name VerifiedSacrifice type check default true\n"
              << "uciok" << std::endl;
}

void print_search_info(std::mutex& io_mutex, const magician::SearchInfo& info) {
    std::lock_guard<std::mutex> lock(io_mutex);
    std::cout << "info depth " << info.depth
              << " multipv " << info.multipv_index;
    if (magician::detail::is_mate_score(info.score)) {
        std::cout << " score mate " << magician::detail::mate_in_moves(info.score);
    } else {
        std::cout << " score cp " << info.score;
    }
    std::cout << " nodes " << info.nodes
              << " time " << info.elapsed_ms;
    if (!info.pv.empty()) {
        std::cout << " pv";
        for (const magician::Move m : info.pv) {
            std::cout << ' ' << m.to_uci();
        }
    }
    std::cout << '\n';
    std::cout.flush();
}

std::int64_t allocate_clock_budget_ms(std::int64_t remaining_ms,
                                      std::int64_t inc_ms,
                                      int movestogo) noexcept {
    if (remaining_ms <= 0) {
        return 1;
    }
    constexpr std::int64_t kSafetyMarginMs = 20;
    const std::int64_t clamped_rem = std::min(remaining_ms, magician::kMaxMovetimeMs);
    const std::int64_t clamped_inc = std::clamp<std::int64_t>(inc_ms, 0, magician::kMaxMovetimeMs);
    const std::int64_t usable = std::max<std::int64_t>(1, clamped_rem - kSafetyMarginMs);
    const std::int64_t divisor = (movestogo > 0) ? std::max(1, movestogo) : 25;
    std::int64_t budget = usable / divisor + clamped_inc / 2;
    // Never exceed 50% of remaining usable time on a single move (except movestogo == 1).
    const std::int64_t hard_cap = (movestogo == 1) ? usable : std::max<std::int64_t>(1, usable / 2);
    budget = std::clamp<std::int64_t>(budget, 1, hard_cap);
    return std::min(budget, magician::kMaxMovetimeMs);
}

void handle_go(std::istringstream& iss,
               const magician::Position& pos,
               const std::vector<std::uint64_t>& history_keys,
               const magician::EngineConfig& config,
               magician::TranspositionTable& tt,
               std::atomic<bool>& stop_flag,
               std::thread& worker,
               std::mutex& io_mutex) {
    stop_worker(stop_flag, worker);

    magician::SearchLimits limits{};
    limits.max_depth = magician::kDefaultTargetDepth;
    limits.multi_pv = std::clamp(config.multi_pv, magician::kMinMultiPV, magician::kMaxMultiPV);
    limits.contempt_cp = std::clamp(config.contempt_cp, magician::kMinContemptCp, magician::kMaxContemptCp);
    limits.chaos = std::clamp(config.chaos, magician::kMinChaos, magician::kMaxChaos);
    limits.legacy_defense = config.legacy_defense;
    limits.verified_sacrifice = config.verified_sacrifice;
    bool has_depth = false;
    bool has_movetime = false;
    bool is_infinite = false;
    bool has_wtime = false;
    bool has_btime = false;
    std::int64_t wtime = 0;
    std::int64_t btime = 0;
    std::int64_t winc = 0;
    std::int64_t binc = 0;
    int movestogo = 0;
    std::string token;

    while (iss >> token) {
        if (token == "depth") {
            std::string val;
            int depth = 0;
            if ((iss >> val) && parse_strict_int(val, depth) && depth >= 1) {
                limits.max_depth = std::clamp(depth, 1, magician::kMaxPly - 2);
                has_depth = true;
            }
        } else if (token == "infinite") {
            is_infinite = true;
        } else if (token == "movetime") {
            std::string val;
            std::int64_t ms = 0;
            if ((iss >> val) && parse_strict_i64(val, ms) && ms >= 1) {
                limits.movetime_ms = ms;
                has_movetime = true;
            }
        } else if (token == "wtime") {
            std::string val;
            if ((iss >> val) && parse_strict_i64(val, wtime) && wtime >= 0) {
                has_wtime = true;
            }
        } else if (token == "btime") {
            std::string val;
            if ((iss >> val) && parse_strict_i64(val, btime) && btime >= 0) {
                has_btime = true;
            }
        } else if (token == "winc") {
            std::string val;
            (void)((iss >> val) && parse_strict_i64(val, winc) && winc >= 0);
        } else if (token == "binc") {
            std::string val;
            (void)((iss >> val) && parse_strict_i64(val, binc) && binc >= 0);
        } else if (token == "movestogo") {
            std::string val;
            int mtg = 0;
            if ((iss >> val) && parse_strict_int(val, mtg) && mtg >= 1) {
                movestogo = mtg;
            }
        }
    }

    if (!has_movetime) {
        if (pos.side_to_move() == magician::Color::White && has_wtime) {
            limits.movetime_ms = allocate_clock_budget_ms(wtime, winc, movestogo);
            has_movetime = true;
        } else if (pos.side_to_move() == magician::Color::Black && has_btime) {
            limits.movetime_ms = allocate_clock_budget_ms(btime, binc, movestogo);
            has_movetime = true;
        }
    }

    if ((has_movetime || is_infinite) && !has_depth) {
        limits.max_depth = magician::kMaxPly - 2;
    }

    stop_flag.store(false, std::memory_order_relaxed);
    limits.stop = &stop_flag;
    limits.tt = &tt;
    limits.repetition_history = history_keys;

    magician::Position search_pos = pos;
    worker = std::thread([search_pos, limits, &io_mutex]() mutable {
        magician::Searcher searcher;
        const magician::SearchResult res = searcher.search(
            search_pos,
            limits,
            [&io_mutex](const magician::SearchInfo& info) {
                print_search_info(io_mutex, info);
            }
        );

        std::lock_guard<std::mutex> lock(io_mutex);
        std::cout << "bestmove " << res.best_move.to_uci() << std::endl;
    });
}

} // namespace

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    magician::EngineConfig config{};
    magician::TranspositionTable tt(config.hash_mb);
    magician::Position pos;
    pos.set_fen(kStartposFen);
    std::vector<std::uint64_t> history_keys;
    std::uint64_t last_root_key = magician::zobrist::compute(pos);
    history_keys.push_back(last_root_key);

    std::atomic<bool> stop_flag{false};
    std::thread worker;
    std::mutex io_mutex;

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) {
            continue;
        }

        if (cmd == "uci") {
            print_uci_id(io_mutex);
        } else if (cmd == "isready") {
            std::lock_guard<std::mutex> lock(io_mutex);
            std::cout << "readyok" << std::endl;
        } else if (cmd == "ucinewgame") {
            stop_worker(stop_flag, worker);
            tt.clear();
            pos.set_fen(kStartposFen);
            history_keys.clear();
            last_root_key = magician::zobrist::compute(pos);
            history_keys.push_back(last_root_key);
        } else if (cmd == "setoption") {
            handle_setoption(iss, config, tt, stop_flag, worker);
        } else if (cmd == "position") {
            stop_worker(stop_flag, worker);
            handle_position(iss, pos, history_keys, last_root_key, tt);
        } else if (cmd == "go") {
            handle_go(iss, pos, history_keys, config, tt, stop_flag, worker, io_mutex);
        } else if (cmd == "stop") {
            stop_worker(stop_flag, worker);
        } else if (cmd == "quit") {
            stop_worker(stop_flag, worker);
            break;
        }
    }

    stop_worker(stop_flag, worker);
    return 0;
}
