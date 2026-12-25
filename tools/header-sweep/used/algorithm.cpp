#include <algorithm>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::vector<int> v{5, 3, 9, 1, 7};
    std::sort(v.begin(), v.end());
    CHECK(std::is_sorted(v.begin(), v.end()));
    CHECK(std::binary_search(v.begin(), v.end(), 7));
    auto it = std::find_if(v.begin(), v.end(), [](int x) { return x > 4; });
    CHECK(it != v.end() && *it == 5);
    CHECK(std::count_if(v.begin(), v.end(), [](int x) { return x % 3 == 0; }) == 2);
    std::reverse(v.begin(), v.end());
    CHECK(v.front() == 9 && *std::max_element(v.begin(), v.end()) == 9);
    std::vector<int> w(v.size());
    std::transform(v.begin(), v.end(), w.begin(), [](int x) { return x * 2; });
    CHECK(w[4] == 2);
    auto r = std::ranges::minmax(v);
    CHECK(r.min == 1 && r.max == 9);
    std::ranges::sort(w, std::greater{});
    CHECK(w.front() == 18);
    return 0;
}
