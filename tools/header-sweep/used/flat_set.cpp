#include <flat_set>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::flat_set<int> s{5, 1, 4, 1, 3};
    CHECK(s.size() == 4);
    CHECK(*s.begin() == 1 && *s.rbegin() == 5);
    auto [it, inserted] = s.insert(2);
    CHECK(inserted && *it == 2);
    CHECK(!s.insert(4).second);
    CHECK(s.contains(3) && s.count(9) == 0);
    s.erase(1);
    CHECK(*s.lower_bound(3) == 3);
    int prev = 0;
    for (int x : s) { CHECK(x > prev); prev = x; }
    std::flat_multiset<int> ms{2, 2, 1};
    CHECK(ms.count(2) == 2);
    return 0;
}
