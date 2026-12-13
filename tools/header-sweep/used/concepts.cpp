#include <concepts>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
template <std::integral T> T twice(T x) { return x * 2; }
template <typename T> requires std::floating_point<T> T half(T x) { return x / 2; }
template <typename T> concept Sizable = requires(T t) { { t.size() } -> std::convertible_to<std::size_t>; };
std::size_t measure(const Sizable auto& s) { return s.size(); }
int main() {
    CHECK(twice(21) == 42);
    CHECK(half(5.0) == 2.5);
    CHECK(measure(std::string("abc")) == 3);
    static_assert(std::same_as<int, int> && !std::same_as<int, long>);
    static_assert(std::derived_from<std::string, std::string>);
    static_assert(std::regular<int> && std::copyable<std::string>);
    static_assert(std::invocable<decltype([](int) {}), int>);
    static_assert(std::totally_ordered<double>);
    return 0;
}
