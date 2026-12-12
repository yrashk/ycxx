#include <unordered_set>
#include <string>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::vector<std::string> words{"a", "b", "a", "c", "b", "d"};
    std::unordered_set<std::string> seen;
    int dups = 0;
    for (const auto& w : words)
        if (!seen.insert(w).second) ++dups;
    CHECK(dups == 2 && seen.size() == 4);
    CHECK(seen.contains("c") && seen.count("z") == 0);
    seen.erase("a");
    CHECK(seen.find("a") == seen.end());
    std::unordered_set<int> nums;
    for (int i = 0; i < 1000; ++i) nums.insert(i % 100);
    CHECK(nums.size() == 100);
    std::unordered_multiset<int> ms{1, 1, 2};
    CHECK(ms.count(1) == 2);
    return 0;
}
