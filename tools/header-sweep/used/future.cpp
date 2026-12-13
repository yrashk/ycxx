#include <future>
#include <thread>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int square(int x) { return x * x; }
int main() {
    auto a = std::async(std::launch::async, square, 7);
    CHECK(a.get() == 49);
    std::promise<int> p;
    std::future<int> f = p.get_future();
    std::thread t([&p] { p.set_value(42); });
    CHECK(f.get() == 42);
    t.join();
    std::packaged_task<int(int)> task(square);
    auto tf = task.get_future();
    task(5);
    CHECK(tf.get() == 25);
    std::promise<void> ep;
    auto ef = ep.get_future();
    ep.set_exception(std::make_exception_ptr(std::runtime_error("boom")));
    try { ef.get(); return 100; } catch (const std::runtime_error&) {}
    auto d = std::async(std::launch::deferred, [] { return 3; });
    CHECK(d.wait_for(std::chrono::seconds(0)) == std::future_status::deferred);
    CHECK(d.get() == 3);
    return 0;
}
