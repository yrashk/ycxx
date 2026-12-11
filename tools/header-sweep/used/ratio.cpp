#include <ratio>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    using half = std::ratio<1, 2>;
    using third = std::ratio<1, 3>;
    using sum = std::ratio_add<half, third>;
    static_assert(sum::num == 5 && sum::den == 6);
    using prod = std::ratio_multiply<half, third>;
    static_assert(prod::den == 6);
    static_assert(std::ratio_less_v<third, half>);
    static_assert(std::ratio_equal_v<std::ratio<2, 4>, half>);
    static_assert(std::kilo::num == 1000 && std::milli::den == 1000);
    using r = std::ratio<10, 4>;
    CHECK(r::num == 5 && r::den == 2);
    CHECK(std::ratio_subtract<half, third>::den == 6);
    return 0;
}
