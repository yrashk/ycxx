// The promise type is a class from std::coroutine_traits; it does not declare both return_value
// and return_void; and await_suspend returns void, bool or a coroutine_handle ([dcl.fct.def.coroutine]/3, /15, [stmt.return.coroutine],
// [expr.await]/3, #318). final-awaiter.reject.cpp covers the final await.
#include "task.h"

struct NoPromise {};
NoPromise no_promise() { co_return; }  //! error

struct Both {
  struct promise_type {
    Both get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() {}
    void return_value(int) {}
    void unhandled_exception() {}
  };
};
Both both() { co_return; }  //! error

// Clang reports the await_suspend declaration, GCC the co_await: one line holds both.
struct BadSuspend { bool await_ready(); int await_suspend(std::coroutine_handle<>); void await_resume(); }; Void bad_suspend() { co_await BadSuspend{}; }  //! error
