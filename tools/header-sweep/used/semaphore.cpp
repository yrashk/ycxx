#include <semaphore>
#include <thread>
#include <vector>
#include <atomic>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::counting_semaphore<4> slots(2);
    std::atomic<int> inside{0}, peak{0};
    std::vector<std::thread> ts;
    for (int i = 0; i < 6; ++i)
        ts.emplace_back([&] {
            slots.acquire();
            int now = ++inside;
            int p = peak.load();
            while (now > p && !peak.compare_exchange_weak(p, now)) {}
            --inside;
            slots.release();
        });
    for (auto& t : ts) t.join();
    CHECK(peak <= 2 && peak >= 1);
    std::binary_semaphore done(0);
    std::thread t([&] { done.release(); });
    done.acquire();
    t.join();
    CHECK(!done.try_acquire());
    return 0;
}
