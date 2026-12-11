#include <mutex>
#include <thread>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::mutex m;
    long counter = 0;
    std::vector<std::thread> ts;
    for (int t = 0; t < 4; ++t)
        ts.emplace_back([&] {
            for (int i = 0; i < 10000; ++i) {
                std::lock_guard<std::mutex> lk(m);
                ++counter;
            }
        });
    for (auto& t : ts) t.join();
    CHECK(counter == 40000);
    std::recursive_mutex rm;
    { std::scoped_lock a(rm); std::scoped_lock b(rm); }
    std::mutex m2;
    { std::scoped_lock both(m, m2); }
    std::unique_lock<std::mutex> ul(m, std::defer_lock);
    CHECK(!ul.owns_lock() && ul.try_lock() && ul.owns_lock());
    ul.unlock();
    std::once_flag once;
    int calls = 0;
    for (int i = 0; i < 3; ++i) std::call_once(once, [&] { ++calls; });
    CHECK(calls == 1);
    return 0;
}
