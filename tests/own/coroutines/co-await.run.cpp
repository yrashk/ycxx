#include <coroutine>

struct Task {
    struct promise_type;
    using Handle = std::coroutine_handle<promise_type>;
    struct promise_type {
        Task get_return_object() { return {Handle::from_promise(*this)}; }
        std::suspend_always initial_suspend() { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() {}
    };

    Handle handle;
};

struct Awaiter {
    int& stage;

    bool await_ready() const { return false; }
    void await_suspend(std::coroutine_handle<>) { stage = 1; }
    int await_resume() const { return stage + 5; }
};

Task wait(int& stage) {
    stage = co_await Awaiter{stage};
}

int main() {
    int stage = 0;
    auto handle = wait(stage).handle;
    if (handle.done() || stage != 0) {
        handle.destroy();
        return 1;
    }

    handle.resume();
    if (handle.done() || stage != 1) {
        handle.destroy();
        return 2;
    }

    handle.resume();
    const bool completed = handle.done() && stage == 6;
    handle.destroy();
    return completed ? 0 : 3;
}
