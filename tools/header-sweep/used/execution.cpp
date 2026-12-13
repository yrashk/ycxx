#include <execution>
#include <algorithm>
#include <numeric>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::vector<int> v(1000);
    std::iota(v.begin(), v.end(), 0);
    std::reverse(v.begin(), v.end());
    std::sort(std::execution::seq, v.begin(), v.end());
    CHECK(v.front() == 0 && v.back() == 999);
    std::for_each(std::execution::unseq, v.begin(), v.end(), [](int& x) { x *= 2; });
    CHECK(v[10] == 20);
    long total = std::reduce(std::execution::seq, v.begin(), v.end(), 0L);
    CHECK(total == 999000L);
    CHECK(std::count_if(std::execution::seq, v.begin(), v.end(), [](int x) { return x % 4 == 0; }) == 500);
    static_assert(std::is_execution_policy_v<std::execution::sequenced_policy>);
    return 0;
}
