#include <stop_token>
#include <thread>
#include <atomic>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::stop_source src;
    std::stop_token tok = src.get_token();
    CHECK(tok.stop_possible() && !tok.stop_requested());
    int calls = 0;
    std::stop_callback cb(tok, [&] { ++calls; });
    CHECK(src.request_stop());
    CHECK(tok.stop_requested() && calls == 1);
    CHECK(!src.request_stop());
    std::atomic<int> loops{0};
    std::jthread worker([&](std::stop_token st) {
        while (!st.stop_requested()) { ++loops; std::this_thread::yield(); }
    });
    while (loops == 0) std::this_thread::yield();
    worker.request_stop();
    worker.join();
    CHECK(loops > 0);
    return 0;
}
