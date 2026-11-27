// std::views::concat over an inplace_vector-backed transform view and a constant array, plus
// two member-pointer transforms (main.cpp: rebuild_hud / SDL_AppQuit).
#include <array>
#include <cstddef>
#include <ranges>
#include <string>
#include <string_view>

#include "compat/inplace_vector.hpp"

struct Frame
{
    void* texture = nullptr;
    int   delay   = 0;
};

struct Line
{
    void* texture = nullptr;
    float w = 0, h = 0;
};

constexpr std::array<std::string_view, 2> kTitle{"title", "subtitle"};

std::size_t probe_concat_text(const std::inplace_vector<std::string, 6>& status)
{
    std::size_t total = 0;
    const auto  as_view = [](const std::string& s) { return std::string_view{s}; };
    for (const std::string_view text : std::views::concat(kTitle, status | std::views::transform(as_view))) {
        total += text.size();
    }
    return total;
}

int probe_concat_members(std::inplace_vector<Frame, 8>& frames, std::inplace_vector<Line, 8>& lines)
{
    int n = 0;
    for (void* p : std::views::concat(frames | std::views::transform(&Frame::texture),
                                      lines | std::views::transform(&Line::texture))) {
        n += p != nullptr;
    }
    return n;
}
