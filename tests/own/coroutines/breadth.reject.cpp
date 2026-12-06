// The rules co_yield, await_transform and operator co_await add (#318): a yield-expression is in
// a suspension context ([expr.yield]/1, [expr.await]/2), the promise needs yield_value, an
// await_transform that cannot take the operand is an error rather than skipped
// ([expr.await]/3.2), and operator co_await is unary ([over.oper.general]) and ambiguous
// overloads are an error ([expr.await]/3.3).
#include "task.h"

int size = sizeof(co_yield 1);  //! error

struct Gen {
  struct promise_type {
    Gen get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    std::suspend_never yield_value(int) { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};

Gen in_handler() {
  try {
  } catch (...) {
    co_yield 1;  //! error
  }
}
Gen unevaluated() {
  using T = decltype(co_yield 1);  //! error
  co_return;
}
Gen not_yieldable() {
  co_yield "no";  //! error
}

Task no_yield_value() {
  co_yield 1;  //! error
  co_return 0;
}

struct Strict {
  struct promise_type {
    Strict get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    Ready await_transform(Ready r) { return r; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
Strict strict() {
  co_await Ready{};
  co_await Maybe{};  //! error
}

struct Unary {
  Ready operator co_await(int) const;  //! error
};
struct Two {};
Ready operator co_await(Two, Two);  //! error

struct Either {};
struct FromEither {
  FromEither(Either);
};
struct ToEither {
  ToEither(Either);
};
Ready operator co_await(FromEither);
Ready operator co_await(ToEither);
Task ambiguous() {
  co_await Either{};  //! error
  co_return 0;
}
