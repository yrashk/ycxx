// CHECKS: initial-suspend await-suspend await-resume-value await-final-suspend
// CHECKS: initial-promise return-value return-final-suspend
#include "../coverage-checks.h"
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

using Coverage = ycxx_test::Checks<7>;

void check_await(Coverage& checks) {
    int stage = 0;
    auto handle = wait(stage).handle;
    if (!checks.check("initial-suspend", !handle.done() && stage == 0)) {
        handle.destroy();
        return;
    }

    handle.resume();
    if (!checks.check("await-suspend", !handle.done() && stage == 1)) {
        handle.destroy();
        return;
    }

    handle.resume();
    checks.check("await-resume-value", stage == 6);
    checks.check("await-final-suspend", handle.done());
    handle.destroy();
}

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

void check_return(Coverage& checks) {
    auto handle = complete().handle;
    if (!checks.check("initial-promise", !handle.done() && handle.promise().value == 0)) {
        handle.destroy();
        return;
    }

    handle.resume();
    checks.check("return-value", handle.promise().value == 7);
    checks.check("return-final-suspend", handle.done());
    handle.destroy();
}

int main() {
    Coverage checks;
    check_await(checks);
    check_return(checks);
    checks.report();
    return checks.passed() ? 0 : 1;
}
