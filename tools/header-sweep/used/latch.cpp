#include <latch>
#include <thread>
#include <vector>
#include <atomic>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::latch ready(4);
    std::atomic<int> sum{0};
    std::vector<std::thread> ts;
    for (int i = 1; i <= 4; ++i)
        ts.emplace_back([&, i] { sum += i; ready.count_down(); });
    ready.wait();
    CHECK(sum == 10);
    CHECK(ready.try_wait());
    for (auto& t : ts) t.join();
    std::latch one(1);
    one.arrive_and_wait();
    CHECK(one.try_wait());
    return 0;
}
