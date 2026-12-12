#include <barrier>
#include <thread>
#include <atomic>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::atomic<int> phases{0};
    std::barrier sync(3, [&]() noexcept { ++phases; });
    std::atomic<int> work{0};
    auto task = [&] {
        for (int i = 0; i < 4; ++i) {
            ++work;
            sync.arrive_and_wait();
        }
    };
    std::thread a(task), b(task), c(task);
    a.join(); b.join(); c.join();
    CHECK(work == 12);
    CHECK(phases == 4);
    return 0;
}
