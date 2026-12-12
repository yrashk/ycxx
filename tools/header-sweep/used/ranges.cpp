#include <ranges>
#include <vector>
#include <string>
#include <algorithm>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::vector<int> v{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    auto evens_squared = v | std::views::filter([](int x) { return x % 2 == 0; })
                           | std::views::transform([](int x) { return x * x; });
    int sum = 0;
    for (int x : evens_squared) sum += x;
    CHECK(sum == 220);
    auto firsts = v | std::views::take(3);
    CHECK(std::ranges::distance(firsts) == 3);
    auto r = v | std::views::reverse | std::views::drop(8);
    CHECK(*r.begin() == 2);
    int n = 0;
    for (int i : std::views::iota(0, 5)) n += i;
    CHECK(n == 10);
    std::string s = "a,bb,ccc";
    std::vector<std::string> parts;
    for (auto part : s | std::views::split(',')) parts.emplace_back(part.begin(), part.end());
    CHECK(parts.size() == 3 && parts[2] == "ccc");
    auto vec = v | std::views::filter([](int x) { return x > 7; }) | std::ranges::to<std::vector>();
    CHECK(vec.size() == 3);
    for (auto [i, x] : std::views::enumerate(v)) CHECK(x == static_cast<int>(i) + 1);
    CHECK(std::ranges::find(v, 4) != v.end());
    return 0;
}
