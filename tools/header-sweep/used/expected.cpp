#include <expected>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
std::expected<int, std::string> parse(const std::string& s) {
    if (s.empty() || s[0] < '0' || s[0] > '9') return std::unexpected("not a number");
    return s[0] - '0';
}
int main() {
    auto a = parse("7");
    CHECK(a.has_value() && *a == 7);
    auto b = parse("x");
    CHECK(!b && b.error() == "not a number");
    CHECK(b.value_or(-1) == -1);
    auto c = a.transform([](int v) { return v * 3; });
    CHECK(c.value() == 21);
    auto d = a.and_then([](int v) -> std::expected<int, std::string> { return v + 1; });
    CHECK(*d == 8);
    auto e = b.or_else([](const std::string&) -> std::expected<int, std::string> { return 0; });
    CHECK(*e == 0);
    try { (void)b.value(); return 100; } catch (const std::bad_expected_access<std::string>& ex) { CHECK(ex.error().size() == 12); }
    std::expected<void, int> ok;
    CHECK(ok.has_value());
    return 0;
}
