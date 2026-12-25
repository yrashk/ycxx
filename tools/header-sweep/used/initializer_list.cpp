#include <initializer_list>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int sum(std::initializer_list<int> xs) {
    int s = 0;
    for (int x : xs) s += x;
    return s;
}
struct Bag {
    int n = 0, first = 0;
    Bag(std::initializer_list<int> xs) : n(static_cast<int>(xs.size())), first(*xs.begin()) {}
};
int main() {
    CHECK(sum({1, 2, 3, 4}) == 10);
    CHECK(sum({}) == 0);
    Bag b{7, 8, 9};
    CHECK(b.n == 3 && b.first == 7);
    auto il = {5, 6};
    CHECK(il.size() == 2 && *(il.end() - 1) == 6);
    CHECK(il.begin()[0] == 5 && il.size() != 0);
    return 0;
}
