#include "src/types.hpp"

#include <algorithm>
#include <charconv>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

namespace {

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

    // Reject trailing unexpected tokens to avoid silent mis-parsing.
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

void print_uci_id() {
    std::cout << "id name " << magician::kEngineName << ' '
              << magician::kEngineVersion << '\n'
              << "id author " << magician::kEngineAuthor << '\n'
              << "option name Hash type spin default "
              << magician::kDefaultHashMB
              << " min " << magician::kMinHashMB
              << " max " << magician::kMaxHashMB << '\n'
              << "uciok" << std::endl;
}

} // namespace

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    magician::EngineConfig config{};
    std::string line;

    while (std::getline(std::cin, line)) {
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) {
            continue;
        }

        if (cmd == "uci") {
            print_uci_id();
        } else if (cmd == "isready") {
            std::cout << "readyok" << std::endl;
        } else if (cmd == "setoption") {
            handle_setoption(iss, config);
        } else if (cmd == "quit") {
            break;
        }
    }

    return 0;
}
