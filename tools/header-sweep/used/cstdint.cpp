#include <cstdint>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::int8_t a = INT8_MIN;
    std::uint16_t b = UINT16_MAX;
    std::int32_t c = -1;
    std::uint64_t d = UINT64_C(1) << 40;
    CHECK(a == -128 && b == 65535 && c < 0 && d == 1099511627776ull);
    static_assert(sizeof(std::int64_t) == 8 && sizeof(std::uint8_t) == 1);
    std::intptr_t ip = reinterpret_cast<std::intptr_t>(&a);
    CHECK(reinterpret_cast<std::int8_t*>(ip) == &a);
    std::int_fast16_t f = 1000;
    std::uint_least32_t l = 70000;
    CHECK(f * 70 == 70000 && l == 70000);
    CHECK(INTMAX_MAX > 0 && SIZE_MAX > 0);
    return 0;
}
