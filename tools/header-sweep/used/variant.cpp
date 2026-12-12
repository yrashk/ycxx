#include <variant>
#include <string>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
template <class... F> struct overloaded : F... { using F::operator()...; };
using Value = std::variant<int, double, std::string>;
int main() {
    std::vector<Value> vals{1, 2.5, std::string("hi"), 4};
    int ints = 0; double dsum = 0; std::size_t chars = 0;
    for (const auto& v : vals)
        std::visit(overloaded{
            [&](int i) { ints += i; },
            [&](double d) { dsum += d; },
            [&](const std::string& s) { chars += s.size(); },
        }, v);
    CHECK(ints == 5 && dsum == 2.5 && chars == 2);
    Value v = 3;
    CHECK(std::holds_alternative<int>(v) && v.index() == 0);
    v = "text";
    CHECK(std::get<std::string>(v) == "text" && std::get_if<int>(&v) == nullptr);
    try { (void)std::get<double>(v); return 100; } catch (const std::bad_variant_access&) {}
    auto len = std::visit([](const auto& x) -> int {
        if constexpr (std::is_same_v<std::decay_t<decltype(x)>, std::string>) return static_cast<int>(x.size());
        else return -1;
    }, v);
    CHECK(len == 4);
    std::variant<std::monostate, int> m;
    CHECK(m.index() == 0);
    v.emplace<double>(1.5);
    CHECK(v.visit([](auto x) { return sizeof(x); }) == sizeof(double));
    return 0;
}
