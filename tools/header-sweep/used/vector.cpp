#include <vector>
#include <algorithm>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct Item { std::string name; int qty; };
int main() {
    std::vector<int> v;
    for (int i = 0; i < 1000; ++i) v.push_back(1000 - i);
    CHECK(v.size() == 1000 && v.front() == 1000);
    std::sort(v.begin(), v.end());
    CHECK(v[0] == 1 && v.back() == 1000);
    long sum = 0;
    for (int x : v) sum += x;
    CHECK(sum == 500500);
    v.erase(std::remove_if(v.begin(), v.end(), [](int x) { return x % 2; }), v.end());
    CHECK(v.size() == 500);
    v.insert(v.begin(), -1);
    v.resize(10);
    CHECK(v[0] == -1 && v.size() == 10);
    std::vector<Item> items;
    items.push_back({"apple", 3});
    items.emplace_back(Item{"pear", 5});
    items.reserve(100);
    CHECK(items.capacity() >= 100 && items[1].name == "pear");
    std::vector<std::vector<int>> grid(3, std::vector<int>(4, 7));
    CHECK(grid[2][3] == 7);
    std::vector<bool> bits(10);
    bits[3] = true;
    CHECK(std::count(bits.begin(), bits.end(), true) == 1);
    std::erase(v, -1);
    CHECK(v.size() == 9);
    std::vector<int> copy = v;
    CHECK(copy == v);
    return 0;
}
