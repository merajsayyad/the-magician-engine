#include "src/movegen.hpp"
#include "src/position.hpp"
#include "src/search.hpp"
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

void handle_setoption(std::istringstream& iss, magician::EngineConfig& config) {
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

    if (name != "Hash" || token != "value") {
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

    int requested_mb = 0;
    if (!parse_strict_int(value_str, requested_mb)) {
        return;
    }

    config.hash_mb = std::clamp(
        requested_mb,
        magician::kMinHashMB,
        magician::kMaxHashMB
    );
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

void handle_position(std::istringstream& iss, magician::Position& pos) {
    std::string token;
    if (!(iss >> token)) {
        return;
    }

    magician::Position next;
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

    if (token == "moves") {
        std::string move_str;
        while (iss >> move_str) {
            if (!apply_uci_move(next, move_str)) {
                return;
            }
        }
    }

    pos = next;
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
              << "uciok" << std::endl;
}

void print_search_info(std::mutex& io_mutex, const magician::SearchInfo& info) {
    std::lock_guard<std::mutex> lock(io_mutex);
    std::cout << "info depth " << info.depth;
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

void stop_worker(std::atomic<bool>& stop_flag, std::thread& worker) {
    stop_flag.store(true, std::memory_order_relaxed);
    if (worker.joinable()) {
        worker.join();
    }
}

void handle_go(std::istringstream& iss,
               const magician::Position& pos,
               std::atomic<bool>& stop_flag,
               std::thread& worker,
               std::mutex& io_mutex) {
    stop_worker(stop_flag, worker);

    magician::SearchLimits limits{};
    bool has_depth = false;
    bool has_movetime = false;
    std::string token;

    while (iss >> token) {
        if (token == "depth") {
            std::string val;
            int depth = 0;
            if ((iss >> val) && parse_strict_int(val, depth) && depth >= 1) {
                limits.max_depth = std::clamp(depth, 1, magician::kMaxPly - 2);
                has_depth = true;
            }
        } else if (token == "movetime") {
            std::string val;
            std::int64_t ms = 0;
            if ((iss >> val) && parse_strict_i64(val, ms) && ms >= 1) {
                limits.movetime_ms = ms;
                has_movetime = true;
            }
        }
    }

    if (has_movetime && !has_depth) {
        limits.max_depth = magician::kMaxPly - 2;
    }

    stop_flag.store(false, std::memory_order_relaxed);
    limits.stop = &stop_flag;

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
    magician::Position pos;
    pos.set_fen(kStartposFen);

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
        } else if (cmd == "setoption") {
            handle_setoption(iss, config);
        } else if (cmd == "position") {
            stop_worker(stop_flag, worker);
            handle_position(iss, pos);
        } else if (cmd == "go") {
            handle_go(iss, pos, stop_flag, worker, io_mutex);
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
