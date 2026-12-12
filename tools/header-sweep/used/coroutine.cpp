#include <coroutine>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct Gen {
    struct promise_type {
        int value = 0;
        Gen get_return_object() { return Gen{std::coroutine_handle<promise_type>::from_promise(*this)}; }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        std::suspend_always yield_value(int v) { value = v; return {}; }
        void return_void() {}
        void unhandled_exception() {}
    };
    std::coroutine_handle<promise_type> h;
    ~Gen() { if (h) h.destroy(); }
    bool next() { h.resume(); return !h.done(); }
    int value() const { return h.promise().value; }
};
Gen count(int n) {
    for (int i = 1; i <= n; ++i) co_yield i;
}
int main() {
    Gen g = count(4);
    int sum = 0;
    while (g.next()) sum += g.value();
    CHECK(sum == 10);
    return 0;
}
