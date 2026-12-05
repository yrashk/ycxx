// #2106: a one-element std::tuple is std::destructible. Its `operator=(const pair<U1, U2>&)`
// indexes `_Types...[1]` in a requires-clause that instantiating the class no longer substitutes.
#include <concepts>
#include <tuple>
#include <type_traits>

static_assert(std::destructible<std::tuple<int>>);
static_assert(std::is_nothrow_destructible_v<std::tuple<int>>);
static_assert(std::is_trivially_destructible_v<std::tuple<int>>);
static_assert(std::destructible<std::tuple<int, long>>);

int main() {}
