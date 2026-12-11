#include <spanstream>
#include <span>
#include <string_view>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    char input[] = "10 20 30";
    std::ispanstream in(std::span<char>(input, sizeof input - 1));
    int a = 0, b = 0, c = 0;
    in >> a >> b >> c;
    CHECK(a + b + c == 60);
    char buf[32];
    std::ospanstream out{std::span<char>(buf)};
    out << "x=" << 42;
    auto written = out.span();
    CHECK(std::string_view(written.data(), written.size()) == "x=42");
    char buf2[32] = {};
    std::spanstream io{std::span<char>(buf2)};
    io << 7 << ' ' << 8;
    int p = 0, q = 0;
    io >> p >> q;
    CHECK(p == 7 && q == 8);
    return 0;
}
