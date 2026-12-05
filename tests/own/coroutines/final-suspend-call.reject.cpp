// The whole final await expression, `co_await promise.final_suspend()`, is not potentially-
// throwing ([dcl.fct.def.coroutine]/15, #318): a final_suspend() that is not noexcept makes it
// potentially-throwing. GCC checks only the awaiter's members (docs/compatibility.toml,
// coroutine-final-suspend-call).
// XFAIL: gcc GCC 16.2 accepts a final_suspend() that is not noexcept
#include "task.h"

struct Throwing {
  struct promise_type {
    Throwing get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
Throwing throwing_final() { co_return; }  //! error
