#include <flat_map>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::flat_map<std::string, int> m;
    m["banana"] = 3;
    m["apple"] = 1;
    m.insert({"cherry", 7});
    m.emplace("date", 4);
    CHECK(m.size() == 4);
    CHECK(m.begin()->first == "apple");
    auto it = m.find("cherry");
    CHECK(it != m.end() && it->second == 7);
    CHECK(m.contains("date") && !m.contains("fig"));
    m.erase("banana");
    int sum = 0;
    for (const auto& [k, v] : m) sum += v;
    CHECK(sum == 12);
    CHECK(m.keys().size() == 3 && m.values()[0] == 1);
    return 0;
}
