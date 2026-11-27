// template for: enumerating a heterogeneous brace list of scalars, loop variable by value.
#include <format>
#include <string>

std::string probe_brace_list_scalars_value(int a, double b, char c)
{
    std::string out;
    template for (auto v : {a, b, c}) {
        out += std::format("{} ", v);
    }
    return out;
}
