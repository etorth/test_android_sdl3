// template for: enumerating a heterogeneous brace list of scalars bound to const auto&.
#include <format>
#include <string>

std::string probe_brace_list_scalars_cref(int a, double b, char c)
{
    std::string out;
    template for (const auto& v : {a, b, c}) {
        out += std::format("{} ", v);
    }
    return out;
}
