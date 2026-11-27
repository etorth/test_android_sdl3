// template for: enumerating a heterogeneous brace list of std::pair prvalues bound to
// const auto& (main.cpp: stats_line).
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>

std::string probe_brace_list_pairs(int fps, int taps, std::size_t frame, bool on)
{
    std::string line;
    template for (const auto& item : {std::pair{"fps", fps},
                                      std::pair{"taps", taps},
                                      std::pair{"frame", frame},
                                      std::pair{"audio", std::string_view{on ? "on" : "off"}}}) {
        if (!line.empty()) {
            line += "   ";
        }
        line += std::format("{}: {}", item.first, item.second);
    }
    return line;
}
