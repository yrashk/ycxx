#include <atomic>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct Point { int x, y; };
int main() {
    std::atomic<int> n{0};
    n.fetch_add(5);
    ++n;
    n += 4;
    CHECK(n.load() == 10);
    int expected = 10;
    CHECK(n.compare_exchange_strong(expected, 20) && n == 20);
    CHECK(n.exchange(3) == 20);
    std::atomic<bool> flag{false};
    flag.store(true, std::memory_order_release);
    CHECK(flag.load(std::memory_order_acquire));
    std::atomic_flag f = ATOMIC_FLAG_INIT;
    CHECK(!f.test_and_set() && f.test());
    std::atomic<Point> p{Point{1, 2}};
    CHECK(p.load().y == 2);
    std::atomic<long> counter{0};
    counter.fetch_sub(2, std::memory_order_relaxed);
    CHECK(counter == -2);
    return 0;
}
