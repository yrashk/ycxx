#include <utility>
#include <string>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
template <typename T> void sink(std::vector<T>& v, T&& x) { v.push_back(std::forward<T>(x)); }
int main() {
    auto p = std::make_pair(1, std::string("one"));
    CHECK(p.first == 1 && p.second == "one");
    auto [n, s] = p;
    CHECK(n == 1 && s == "one");
    int a = 1, b = 2;
    std::swap(a, b);
    CHECK(a == 2 && b == 1);
    int old = std::exchange(a, 10);
    CHECK(old == 2 && a == 10);
    std::string moved = std::move(s);
    CHECK(moved == "one");
    std::vector<std::string> v;
    sink(v, std::string("x"));
    CHECK(v.size() == 1);
    CHECK(std::cmp_less(-1, 1u) && !std::cmp_equal(-1, static_cast<unsigned>(-1)));
    CHECK(std::in_range<unsigned char>(200) && !std::in_range<unsigned char>(300));
    const int& cr = std::as_const(a);
    CHECK(cr == 10);
    std::pair<int, int> q{1, 2}, r{1, 3};
    CHECK(q < r);
    using seq = std::make_index_sequence<4>;
    static_assert(seq::size() == 4);
    return 0;
}
