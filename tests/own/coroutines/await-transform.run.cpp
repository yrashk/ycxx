// await_transform ([expr.await]/3.2): when the promise's class has a member named
// await_transform, `co_await e` awaits `promise.await_transform(e)`, chosen by overload
// resolution like any member call. The initial and final awaits and co_yield do not go through
// it (#318).
// STDOUT-CHECKS: transform-int transform-pointer yield-untransformed transformed-results
// STDOUT: transform(int 4)
// STDOUT: transform(const char* hi)
// STDOUT: yield 5 is not transformed
// STDOUT: 4 + 2 + 5 = 11
#include <coroutine>
#include <cstdio>
#include <cstring>

struct Value {
  int v;
  bool await_ready() noexcept { return true; }
  void await_suspend(std::coroutine_handle<>) noexcept {}
  int await_resume() noexcept { return v; }
};

struct Task {
  struct promise_type {
    int result = 0, yielded = 0;
    Task get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    Value await_transform(int i) {
      std::printf("transform(int %d)\n", i);
      return {i};
    }
    Value await_transform(const char* s) {
      std::printf("transform(const char* %s)\n", s);
      return {int(std::strlen(s))};
    }
    std::suspend_never yield_value(int v) {
      yielded = v;
      std::printf("yield %d is not transformed\n", v);
      return {};
    }
    void return_value(int v) { result = v; }
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

Task run() {
  const int a = co_await 4;
  const int b = co_await "hi";
  co_yield 5;
  co_return a + b + 5;
}

int main() {
  Task t = run();
  t.h.resume();
  std::printf("4 + 2 + 5 = %d\n", t.h.promise().result);
  t.h.destroy();
}
