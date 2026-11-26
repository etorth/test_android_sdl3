// Toolchain smoke test: checks that the patched NDK can compile and link the C++26 features
// the app uses, before the (much slower) Gradle build starts.
#include <format>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "compat/inplace_vector.hpp"

struct Point
{
    int   x;
    float y;
};

extern "C" int smoke_entry(int seed)
{
    // std::inplace_vector
    std::inplace_vector<int, 4> small{seed, 2, 3};
    if (!small.try_push_back(4) || small.try_push_back(5)) {
        return -1;
    }

    // std::views::concat
    const std::vector<int> more{10, 20};
    int sum = 0;
    for (const int v : std::views::concat(small, more)) {
        sum += v;
    }

    // template for: destructuring (tuple, aggregate) and enumerating (brace list)
    std::string text;
    template for (const auto& v : std::tuple{1, 2.5, std::string_view{"three"}}) {
        text += std::format("{} ", v);
    }
    template for (auto member : Point{7, 8.5f}) {
        text += std::format("{} ", member);
    }
    template for (auto v : {1, 2, 3}) {
        sum += v;
    }

    // Exceptions through libc++abi + libunwind.
    try {
        throw std::runtime_error(text);
    } catch (const std::exception& e) {
        sum += static_cast<int>(std::string_view{e.what()}.size());
    }
    return sum;
}
