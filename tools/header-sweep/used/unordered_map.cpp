#include <unordered_map>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct Key { int a, b; bool operator==(const Key&) const = default; };
struct KeyHash { std::size_t operator()(const Key& k) const { return std::hash<int>{}(k.a * 31 + k.b); } };
int main() {
    std::unordered_map<std::string, int> wc;
    for (const char* w : {"the", "cat", "the", "hat", "the"}) ++wc[w];
    CHECK(wc.size() == 3 && wc["the"] == 3 && wc.at("cat") == 1);
    CHECK(wc.find("dog") == wc.end() && wc.contains("hat"));
    wc.erase("cat");
    int total = 0;
    for (const auto& [w, n] : wc) total += n;
    CHECK(total == 4);
    std::unordered_map<Key, std::string, KeyHash> grid;
    grid[{1, 2}] = "x";
    grid.emplace(Key{3, 4}, "y");
    CHECK(grid.at({3, 4}) == "y" && grid.count({1, 2}) == 1);
    std::unordered_map<int, int> big;
    for (int i = 0; i < 10000; ++i) big[i] = i * 2;
    CHECK(big.size() == 10000 && big[9999] == 19998 && big.load_factor() <= big.max_load_factor());
    big.reserve(20000);
    CHECK(big.bucket_count() >= 20000 / big.max_load_factor() - 1);
    return 0;
}
