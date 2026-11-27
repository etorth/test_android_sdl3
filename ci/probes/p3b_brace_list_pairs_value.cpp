// template for: enumerating a heterogeneous brace list of std::pair prvalues, loop variable
// by value (variant of p3a, which binds by const auto& and crashes clang 23.1.6).
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>

std::string probe_brace_list_pairs_value(int fps, std::size_t frame, bool on)
{
    std::string line;
    template for (auto item : {std::pair{"fps", fps},
                               std::pair{"frame", frame},
                               std::pair{"audio", std::string_view{on ? "on" : "off"}}}) {
        line += std::format("{}: {} ", item.first, item.second);
    }
    return line;
}
