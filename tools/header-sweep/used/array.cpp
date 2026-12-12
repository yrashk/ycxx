#include <array>
#include <algorithm>
#include <stdexcept>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::array<int, 5> a{4, 2, 5, 1, 3};
    std::sort(a.begin(), a.end());
    CHECK(a.front() == 1 && a.back() == 5 && a.size() == 5);
    int sum = 0;
    for (int x : a) sum += x;
    CHECK(sum == 15);
    auto b = std::to_array({1, 2, 3});
    CHECK(b.size() == 3 && std::get<2>(b) == 3);
    std::array<int, 5> c = a;
    CHECK(c == a);
    c.fill(7);
    CHECK(c[3] == 7 && c != a);
    try { (void)a.at(9); return 100; } catch (const std::out_of_range&) {}
    return 0;
}
