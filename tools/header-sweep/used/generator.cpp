#include <generator>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
std::generator<int> fib(int n) {
    int a = 0, b = 1;
    for (int i = 0; i < n; ++i) {
        co_yield a;
        int t = a + b;
        a = b;
        b = t;
    }
}
std::generator<int> twice(int n) {
    co_yield std::ranges::elements_of(fib(n));
    co_yield std::ranges::elements_of(fib(n));
}
int main() {
    int sum = 0, count = 0;
    for (int x : fib(10)) { sum += x; ++count; }
    CHECK(count == 10 && sum == 88);
    int total = 0;
    for (int x : twice(5)) total += x;
    CHECK(total == 14);
    return 0;
}
