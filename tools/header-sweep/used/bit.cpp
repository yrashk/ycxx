#include <bit>
#include <cstdint>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::uint32_t x = 0b1011'0000;
    CHECK(std::popcount(x) == 3);
    CHECK(std::countr_zero(x) == 4);
    CHECK(std::countl_zero(x) == 24);
    CHECK(std::has_single_bit(64u) && !std::has_single_bit(65u));
    CHECK(std::bit_ceil(65u) == 128u && std::bit_floor(65u) == 64u);
    CHECK(std::bit_width(255u) == 8);
    CHECK(std::rotl(std::uint8_t{0x81}, 1) == 0x03);
    float f = 1.0f;
    CHECK(std::bit_cast<std::uint32_t>(f) == 0x3f800000u);
    CHECK(std::byteswap(std::uint16_t{0x1234}) == 0x3412);
    CHECK(std::endian::native == std::endian::little || std::endian::native == std::endian::big);
    return 0;
}
