#include <cstddef>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct S { char a; int b; };
int main() {
    std::size_t n = sizeof(S);
    std::ptrdiff_t d = &(&n)[1] - &n;
    CHECK(d == 1 && n >= 5);
    CHECK(offsetof(S, b) >= 1);
    std::byte b{0x0f};
    b |= std::byte{0xf0};
    CHECK(std::to_integer<int>(b) == 0xff);
    CHECK(std::to_integer<int>(b >> 4) == 0x0f);
    std::nullptr_t np = nullptr;
    int* p = np;
    CHECK(p == nullptr);
    static_assert(alignof(std::max_align_t) >= alignof(double));
    return 0;
}
