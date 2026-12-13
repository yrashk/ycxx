#include <thread>
#include <vector>
#include <atomic>
#include <chrono>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
void work(std::atomic<int>& acc, int n) { acc += n; }
int main() {
    std::atomic<int> acc{0};
    std::vector<std::thread> ts;
    for (int i = 1; i <= 8; ++i) ts.emplace_back(work, std::ref(acc), i);
    for (auto& t : ts) t.join();
    CHECK(acc == 36);
    std::thread::id main_id = std::this_thread::get_id();
    std::thread::id other;
    std::thread t([&] { other = std::this_thread::get_id(); });
    t.join();
    CHECK(other != main_id && other != std::thread::id{});
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(std::thread::hardware_concurrency() >= 1);
    int result = 0;
    {
        std::jthread j([&] { result = 5; });
    }
    CHECK(result == 5);
    return 0;
}
