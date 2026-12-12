#include <shared_mutex>
#include <mutex>
#include <thread>
#include <vector>
#include <map>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::shared_mutex m;
    std::map<int, int> table;
    std::vector<std::thread> ts;
    for (int w = 0; w < 2; ++w)
        ts.emplace_back([&, w] {
            for (int i = 0; i < 100; ++i) {
                std::unique_lock lk(m);
                table[w * 100 + i] = i;
            }
        });
    long reads = 0;
    std::mutex rm;
    for (int r = 0; r < 2; ++r)
        ts.emplace_back([&] {
            for (int i = 0; i < 100; ++i) {
                std::shared_lock lk(m);
                std::lock_guard g(rm);
                reads += static_cast<long>(table.size()) >= 0;
            }
        });
    for (auto& t : ts) t.join();
    CHECK(table.size() == 200 && reads == 200);
    std::shared_lock sl(m);
    CHECK(sl.owns_lock() && m.try_lock_shared());
    m.unlock_shared();
    return 0;
}
