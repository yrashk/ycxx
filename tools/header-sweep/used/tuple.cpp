#include <tuple>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
std::tuple<int, std::string, double> record() { return {7, "seven", 7.5}; }
int main() {
    auto t = record();
    CHECK(std::get<0>(t) == 7 && std::get<std::string>(t) == "seven");
    auto [i, s, d] = record();
    CHECK(i == 7 && s.size() == 5 && d == 7.5);
    int a; std::string b;
    std::tie(a, b, std::ignore) = t;
    CHECK(a == 7 && b == "seven");
    auto cat = std::tuple_cat(std::make_tuple(1), std::make_tuple('c', 2u));
    static_assert(std::tuple_size_v<decltype(cat)> == 3);
    CHECK(std::get<1>(cat) == 'c');
    int sum = std::apply([](int x, char, unsigned y) { return x + static_cast<int>(y); }, cat);
    CHECK(sum == 3);
    CHECK(std::make_tuple(1, 2) < std::make_tuple(1, 3));
    auto fw = std::forward_as_tuple(a, b);
    std::get<0>(fw) = 9;
    CHECK(a == 9);
    return 0;
}
