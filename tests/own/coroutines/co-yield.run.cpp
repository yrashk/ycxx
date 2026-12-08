// CHECKS: initial-suspend initial-promise first-yield first-yield-value second-yield
// CHECKS: second-yield-value final-suspend
#include "../coverage-checks.h"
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

using Coverage = ycxx_test::Checks<7>;

static void exercise(Coverage& checks) {
    auto handle = values().handle;
    if (!checks.check("initial-suspend", !handle.done())) {
        handle.destroy();
        return;
    }
    checks.check("initial-promise", handle.promise().value == 0);

    handle.resume();
    if (!checks.check("first-yield", !handle.done())) {
        handle.destroy();
        return;
    }
    checks.check("first-yield-value", handle.promise().value == 3);

    handle.resume();
    if (!checks.check("second-yield", !handle.done())) {
        handle.destroy();
        return;
    }
    checks.check("second-yield-value", handle.promise().value == 5);

    handle.resume();
    checks.check("final-suspend", handle.done());
    handle.destroy();
}

int main() {
    Coverage checks;
    exercise(checks);
    checks.report();
    return checks.passed() ? 0 : 1;
}
