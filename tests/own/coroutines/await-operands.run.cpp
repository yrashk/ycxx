// A full-expression whose potentially-throwing calls and co_await operands interleave: a call's
// result lives across a later suspension, and two co_awaits' results meet in one expression
// ([expr.await], [intro.execution]). In a coroutine with landing pads each such call is an
// invoke, whose result reaches its frame slot in the invoke's normal block (#318, #2811's review).
// GCC 16.2 and Clang 23 print 42 and 3.
// CHECKS: call-then-await two-awaits
#include "../coverage-checks.h"
#include <coroutine>

struct R {
  struct promise_type {
    R get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};
struct Aw {
  int v;
  bool await_ready() { return false; }
  void await_suspend(std::coroutine_handle<>) {}
  int await_resume() { return v; }
};
int g() { return 40; }
int add(int a, int b) { return a + b; }

int called = 0, summed = 0;
R call_then_await() { called = add(g(), co_await Aw{2}); }
R two_awaits() { summed = co_await Aw{1} + co_await Aw{2}; }

void drive(R r) {
  while (!r.h.done()) r.h.resume();
  r.h.destroy();
}

using Coverage = ycxx_test::Checks<2>;

int main() {
  Coverage checks;
  drive(call_then_await());
  checks.check("call-then-await", called == 42);
  drive(two_awaits());
  checks.check("two-awaits", summed == 3);
  checks.report();
}
