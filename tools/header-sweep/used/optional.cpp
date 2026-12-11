#include <optional>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
std::optional<int> find_even(int x) {
    if (x % 2 == 0) return x;
    return std::nullopt;
}
int main() {
    auto a = find_even(4);
    CHECK(a && *a == 4 && a.value() == 4);
    auto b = find_even(3);
    CHECK(!b.has_value() && b.value_or(-1) == -1);
    std::optional<std::string> s;
    s.emplace("text");
    CHECK(s->size() == 4);
    s = std::nullopt;
    CHECK(!s);
    try { (void)b.value(); return 100; } catch (const std::bad_optional_access&) {}
    auto c = a.transform([](int v) { return v * 10; });
    CHECK(c == 40);
    auto d = b.or_else([] { return std::optional<int>(7); });
    CHECK(*d == 7);
    auto e = a.and_then(find_even);
    CHECK(e == 4);
    auto o = std::make_optional<std::string>(3, 'z');
    CHECK(*o == "zzz" && o != std::nullopt);
    return 0;
}
