#include <type_traits>
#include <string>
#include <utility>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
template <typename T> auto describe(T) {
    if constexpr (std::is_integral_v<T>) return 1;
    else if constexpr (std::is_floating_point_v<T>) return 2;
    else return 3;
}
template <typename T, std::enable_if_t<std::is_arithmetic_v<T>, int> = 0> T twice(T x) { return x + x; }
int main() {
    static_assert(std::is_same_v<std::remove_cvref_t<const int&>, int>);
    static_assert(std::is_same_v<std::decay_t<int[3]>, int*>);
    static_assert(std::is_same_v<std::conditional_t<true, int, long>, int>);
    static_assert(std::is_base_of_v<std::exception, std::exception>);
    static_assert(std::is_trivially_copyable_v<int> && !std::is_trivially_copyable_v<std::string>);
    static_assert(std::is_nothrow_move_constructible_v<std::string>);
    static_assert(std::is_same_v<std::common_type_t<int, double>, double>);
    static_assert(std::is_same_v<std::invoke_result_t<decltype(twice<int>), int>, int>);
    CHECK(describe(1) == 1 && describe(1.0) == 2 && describe("s") == 3);
    CHECK(twice(4) == 8);
    enum class E : short { a };
    static_assert(std::is_same_v<std::underlying_type_t<E>, short>);
    CHECK(std::to_underlying(E::a) == 0);
    CHECK(!std::is_constant_evaluated());
    return 0;
}
