// template for: destructuring a local tuple of heterogeneous std::pair values
// (main.cpp: stats_line, the workaround for p3a).
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

std::string probe_tuple_of_pairs(int fps, int taps, std::size_t frame, bool on)
{
    const std::tuple items{std::pair{"fps", fps},
                           std::pair{"taps", taps},
                           std::pair{"frame", frame},
                           std::pair{"audio", std::string_view{on ? "on" : "off"}}};
    std::string line;
    template for (const auto& item : items) {
        if (!line.empty()) {
            line += "   ";
        }
        line += std::format("{}: {}", item.first, item.second);
    }
    return line;
}
