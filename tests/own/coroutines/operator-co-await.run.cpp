// operator co_await ([expr.await]/3.3, [over.oper.general]): a member or a non-member found by
// overload resolution turns the operand into the awaiter, after await_transform. It applies to
// every await, the initial and final ones and co_yield's included; without a viable one the
// operand is the awaiter (#318).
// STDOUT-CHECKS: initial-await member-operator non-member-operator yield-await transformed-operand
// STDOUT-CHECKS: final-await awaited-values
// STDOUT: initial through operator co_await
// STDOUT: member co_await: 3
// STDOUT: non-member co_await: 4
// STDOUT: yield 7 through operator co_await
// STDOUT: transformed 9, then operator co_await
// STDOUT: final through operator co_await
// STDOUT: sum 3 + 4 + 9 + 0 = 16
#include <coroutine>
#include <cstdio>

struct Now {
  int v;
  bool await_ready() noexcept { return true; }
  void await_suspend(std::coroutine_handle<>) noexcept {}
  int await_resume() noexcept { return v; }
};

struct Member {
  int v;
  Now operator co_await() const {
    std::printf("member co_await: %d\n", v);
    return {v};
  }
};

namespace lib {
struct Free {
  int v;
};
Now operator co_await(Free f) {  // found by argument-dependent lookup
  std::printf("non-member co_await: %d\n", f.v);
  return {f.v};
}
}  // namespace lib

struct Traced {
  const char* what;
  bool suspend;
};
struct TracedAwaiter {
  bool suspend;
  bool await_ready() noexcept { return !suspend; }
  void await_suspend(std::coroutine_handle<>) noexcept {}
  void await_resume() noexcept {}
};
TracedAwaiter operator co_await(Traced t) noexcept {
  std::printf("%s through operator co_await\n", t.what);
  return {t.suspend};
}

struct Transformed {
  int v;
};
Now operator co_await(Transformed t) {
  std::printf("transformed %d, then operator co_await\n", t.v);
  return {t.v};
}

struct Task {
  struct promise_type {
    int result = 0;
    Task get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    Traced initial_suspend() noexcept { return {"initial", true}; }
    Traced final_suspend() noexcept { return {"final", true}; }
    Traced yield_value(int v) {
      std::printf("yield %d", v);
      return {"", false};
    }
    void return_value(int v) { result = v; }
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

struct Transforming {
  struct promise_type {
    int result = 0;
    Transforming get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    Transformed await_transform(int v) { return {v}; }
    void return_value(int v) { result = v; }
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

Transforming transformed() { co_return co_await 9; }

Task run() {
  const int a = co_await Member{3};
  const int b = co_await lib::Free{4};
  co_yield 7;
  Transforming t = transformed();
  const int c = t.h.promise().result;
  t.h.destroy();
  co_return a + b + c + (co_await std::suspend_never{}, 0);
}

int main() {
  Task t = run();
  t.h.resume();
  std::printf("sum 3 + 4 + 9 + 0 = %d\n", t.h.promise().result);
  t.h.destroy();
}
