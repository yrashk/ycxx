#include <functional>
#include <vector>
#include <algorithm>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int add(int a, int b) { return a + b; }
struct Counter { int n = 0; int bump(int k) { return n += k; } };
int main() {
    std::function<int(int, int)> f = add;
    CHECK(f(2, 3) == 5);
    f = [](int a, int b) { return a * b; };
    CHECK(f(4, 5) == 20);
    auto add10 = std::bind(add, std::placeholders::_1, 10);
    CHECK(add10(5) == 15);
    auto add1 = std::bind_front(add, 1);
    CHECK(add1(1) == 2);
    Counter c;
    CHECK(std::invoke(&Counter::bump, c, 3) == 3);
    std::vector<int> v{3, 1, 2};
    std::sort(v.begin(), v.end(), std::greater<>{});
    CHECK(v[0] == 3);
    int x = 1;
    auto r = std::ref(x);
    r.get() = 9;
    CHECK(x == 9 && std::hash<int>{}(5) == std::hash<int>{}(5));
    std::function<void()> empty;
    CHECK(!empty);
    std::move_only_function<int()> m = [p = 7] { return p; };
    CHECK(m() == 7);
    return 0;
}
