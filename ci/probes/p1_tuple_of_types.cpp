// template for: destructuring a prvalue tuple of empty types, calling static members through
// the loop variable (main.cpp: init_libraries / quit_libraries).
#include <tuple>

struct LibA
{
    static constexpr const char* name = "A";
    static bool init() { return true; }
};

struct LibB
{
    static constexpr const char* name = "B";
    static bool init() { return false; }
};

using Libs = std::tuple<LibA, LibB>;

int probe_tuple_of_types()
{
    int  n      = 0;
    bool all_ok = true;
    template for (auto lib : Libs{}) {
        const bool ok = all_ok && lib.init();
        n += lib.name[0];
        all_ok = ok;
    }
    return all_ok ? n : -n;
}
