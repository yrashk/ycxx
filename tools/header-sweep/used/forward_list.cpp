#include <forward_list>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::forward_list<int> l{3, 1, 2};
    l.push_front(5);
    CHECK(l.front() == 5);
    l.sort();
    CHECK(l.front() == 1);
    l.insert_after(l.begin(), 9);
    l.remove(3);
    int sum = 0, n = 0;
    for (int x : l) { sum += x; ++n; }
    CHECK(n == 4 && sum == 17);
    l.reverse();
    CHECK(l.front() == 5);
    std::forward_list<int> m{0, 100};
    l.sort();
    l.merge(m);
    CHECK(std::distance(l.begin(), l.end()) == 6);
    l.clear();
    CHECK(l.empty());
    return 0;
}
