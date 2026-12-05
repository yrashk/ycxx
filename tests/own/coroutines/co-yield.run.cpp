#include <coroutine>

struct Sequence {
    struct promise_type;
    using Handle = std::coroutine_handle<promise_type>;
    struct promise_type {
        int value = 0;

        Sequence get_return_object() { return {Handle::from_promise(*this)}; }
        std::suspend_always initial_suspend() { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        std::suspend_always yield_value(int next) {
            value = next;
            return {};
        }
        void return_void() {}
        void unhandled_exception() {}
    };

    Handle handle;
};

Sequence values() {
    co_yield 3;
    co_yield 5;
}

int main() {
    auto handle = values().handle;
    if (handle.done() || handle.promise().value != 0) {
        handle.destroy();
        return 1;
    }

    for (int expected = 3; expected <= 5; expected += 2) {
        handle.resume();
        if (handle.done() || handle.promise().value != expected) {
            handle.destroy();
            return 2;
        }
    }

    handle.resume();
    const bool completed = handle.done();
    handle.destroy();
    return completed ? 0 : 3;
}
