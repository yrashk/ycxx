#include <deque>
#include <algorithm>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::deque<int> d;
    for (int i = 0; i < 100; ++i) {
        d.push_back(i);
        d.push_front(-i);
    }
    CHECK(d.size() == 200 && d.front() == -99 && d.back() == 99);
    d.pop_front();
    d.pop_back();
    CHECK(d[0] == -98 && d.at(197) == 98);
    d.insert(d.begin() + 1, 1000);
    CHECK(d[1] == 1000);
    std::sort(d.begin(), d.end());
    CHECK(d.back() == 1000);
    long sum = 0;
    for (int x : d) sum += x;
    CHECK(sum == 1000);
    d.clear();
    CHECK(d.empty());
    return 0;
}
