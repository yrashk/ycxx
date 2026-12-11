#include <condition_variable>
#include <mutex>
#include <thread>
#include <queue>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::mutex m;
    std::condition_variable cv;
    std::queue<int> q;
    bool done = false;
    std::thread producer([&] {
        for (int i = 1; i <= 5; ++i) {
            { std::lock_guard lk(m); q.push(i); }
            cv.notify_one();
        }
        { std::lock_guard lk(m); done = true; }
        cv.notify_one();
    });
    int sum = 0;
    for (;;) {
        std::unique_lock lk(m);
        cv.wait(lk, [&] { return !q.empty() || done; });
        while (!q.empty()) { sum += q.front(); q.pop(); }
        if (done) break;
    }
    producer.join();
    CHECK(sum == 15);
    return 0;
}
