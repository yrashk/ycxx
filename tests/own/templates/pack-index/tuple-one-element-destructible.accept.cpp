// #2106: a one-element std::tuple is std::destructible. Its `operator=(const pair<U1, U2>&)`
// indexes `_Types...[1]` in a requires-clause that instantiating the class no longer substitutes.
// XFAIL: ycxx instantiating std::tuple still reports a braced call argument in `__implicit_default` (#329) and a value-dependent static constexpr member in special members' requires-clauses (#340)
#include <concepts>
#include <tuple>
#include <type_traits>

static_assert(std::destructible<std::tuple<int>>);
static_assert(std::is_nothrow_destructible_v<std::tuple<int>>);
static_assert(std::is_trivially_destructible_v<std::tuple<int>>);
static_assert(std::destructible<std::tuple<int, long>>);

int main() {}
