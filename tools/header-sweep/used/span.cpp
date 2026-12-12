#include <span>
#include <vector>
#include <array>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int sum(std::span<const int> s) {
    int t = 0;
    for (int x : s) t += x;
    return t;
}
void doubled(std::span<int> s) { for (int& x : s) x *= 2; }
int main() {
    std::vector<int> v{1, 2, 3, 4, 5};
    int c[] = {10, 20};
    std::array<int, 3> a{7, 8, 9};
    CHECK(sum(v) == 15 && sum(c) == 30 && sum(a) == 24);
    std::span<int> s(v);
    CHECK(s.size() == 5 && s.front() == 1 && s.back() == 5);
    CHECK(sum(s.subspan(1, 3)) == 9 && sum(s.first(2)) == 3 && sum(s.last(2)) == 9);
    doubled(s.subspan(3));
    CHECK(v[3] == 8 && v[4] == 10);
    std::span<int, 2> fixed(c);
    static_assert(fixed.extent == 2);
    CHECK(fixed[1] == 20 && s.size_bytes() == 5 * sizeof(int));
    auto bytes = std::as_bytes(fixed);
    CHECK(bytes.size() == 2 * sizeof(int));
    CHECK(s.at(0) == 1);
    return 0;
}
