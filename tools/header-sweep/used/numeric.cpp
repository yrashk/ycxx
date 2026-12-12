#include <numeric>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::vector<int> v(5);
    std::iota(v.begin(), v.end(), 1);
    CHECK(std::accumulate(v.begin(), v.end(), 0) == 15);
    CHECK(std::accumulate(v.begin(), v.end(), 1, [](int a, int b) { return a * b; }) == 120);
    CHECK(std::reduce(v.begin(), v.end()) == 15);
    std::vector<int> ps(5);
    std::partial_sum(v.begin(), v.end(), ps.begin());
    CHECK(ps[4] == 15 && ps[2] == 6);
    CHECK(std::inner_product(v.begin(), v.end(), v.begin(), 0) == 55);
    std::vector<int> diff(5);
    std::adjacent_difference(ps.begin(), ps.end(), diff.begin());
    CHECK(diff == v);
    CHECK(std::gcd(12, 18) == 6 && std::lcm(4, 6) == 12);
    CHECK(std::midpoint(2, 8) == 5);
    std::vector<int> ex(5);
    std::exclusive_scan(v.begin(), v.end(), ex.begin(), 0);
    CHECK(ex[0] == 0 && ex[4] == 10);
    CHECK(std::transform_reduce(v.begin(), v.end(), 0, std::plus<>{}, [](int x) { return x * x; }) == 55);
    return 0;
}
