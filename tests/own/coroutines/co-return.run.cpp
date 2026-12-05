#include <coroutine>

struct Result {
    struct promise_type;
    using Handle = std::coroutine_handle<promise_type>;
    struct promise_type {
        int value = 0;

        Result get_return_object() { return {Handle::from_promise(*this)}; }
        std::suspend_always initial_suspend() { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_value(int result) { value = result; }
        void unhandled_exception() {}
    };

    Handle handle;
};

Result complete() { co_return 7; }

int main() {
    auto handle = complete().handle;
    if (handle.done() || handle.promise().value != 0) {
        handle.destroy();
        return 1;
    }

    handle.resume();
    const bool completed = handle.done() && handle.promise().value == 7;
    handle.destroy();
    return completed ? 0 : 2;
}
