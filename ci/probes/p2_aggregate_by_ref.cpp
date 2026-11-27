// template for: destructuring an aggregate through a const reference parameter, with a
// running index and std::format (main.cpp: log_config).
#include <array>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

struct Config
{
    int   w     = 1280;
    int   h     = 720;
    float gain  = 0.35f;
    bool  vsync = true;
};

constexpr std::array<std::string_view, 4> kNames{"w", "h", "gain", "vsync"};

std::string probe_aggregate_by_ref(const Config& cfg)
{
    std::string out;
    std::size_t index = 0;
    template for (const auto& field : cfg) {
        out += std::format("{}={} ", kNames[index++], field);
    }
    return out;
}

std::string probe_aggregate_call() { return probe_aggregate_by_ref(Config{}); }
