#include <bitset>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::bitset<8> b("10110010");
    CHECK(b.count() == 4);
    CHECK(b.test(1) && !b.test(0));
    b.set(0).reset(7).flip(2);
    CHECK(b.to_string() == "00110111");
    CHECK(b.to_ulong() == 0x37);
    std::bitset<8> m(0x0f);
    CHECK((b & m).to_ulong() == 0x07);
    CHECK((b | m).count() == 6);
    CHECK((b << 2).to_ulong() == 0xdc);
    CHECK(!b.all() && b.any() && !std::bitset<4>().any());
    return 0;
}
