#include <set>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::set<int> s{5, 1, 4, 1, 3};
    CHECK(s.size() == 4 && *s.begin() == 1 && *s.rbegin() == 5);
    auto [it, ok] = s.insert(2);
    CHECK(ok && *it == 2 && !s.insert(3).second);
    CHECK(s.contains(4) && s.count(9) == 0 && s.find(7) == s.end());
    s.erase(1);
    CHECK(*s.lower_bound(3) == 3 && *s.upper_bound(3) == 4);
    int prev = 0;
    for (int x : s) { CHECK(x > prev); prev = x; }
    std::set<std::string, std::greater<>> words{"b", "c", "a"};
    CHECK(*words.begin() == "c");
    std::multiset<int> ms{2, 2, 1};
    CHECK(ms.count(2) == 2);
    std::erase_if(s, [](int x) { return x % 2 == 0; });
    CHECK(s.size() == 2);
    return 0;
}
