#include <map>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::map<std::string, int> ages;
    ages["alice"] = 30;
    ages["bob"] = 25;
    ages.insert({"carol", 35});
    ages.emplace("dave", 40);
    auto [it, ok] = ages.try_emplace("bob", 99);
    CHECK(!ok && it->second == 25);
    CHECK(ages.size() == 4 && ages.at("carol") == 35);
    auto f = ages.find("dave");
    CHECK(f != ages.end() && f->second == 40);
    CHECK(ages.contains("alice") && ages.count("eve") == 0);
    ages.erase("alice");
    CHECK(ages.begin()->first == "bob");
    int sum = 0;
    for (const auto& [name, age] : ages) sum += age;
    CHECK(sum == 100);
    CHECK(ages.lower_bound("c")->first == "carol");
    std::multimap<int, char> mm{{1, 'a'}, {1, 'b'}, {2, 'c'}};
    CHECK(mm.count(1) == 2);
    auto node = ages.extract("dave");
    CHECK(node.key() == "dave" && ages.size() == 2);
    return 0;
}
