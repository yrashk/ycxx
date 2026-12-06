// [dcl.fct.def.coroutine]/5: a coroutine's function-body, its function-try-block handlers
// included, is the statement the replacement body runs. A handler's co_return reaches the
// same promise as the protected block's. GCC and Clang agree.
// REQUIRES: linux
// PARITY: #1930
#include <coroutine>

struct Problem {
  int code;
};

struct Task {
  struct promise_type {
    int value = 0;
    Task get_return_object() { return Task{std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_value(int v) { value = v; }
    void unhandled_exception() { value = -100; }
  };
  std::coroutine_handle<promise_type> handle;
};

Task compute(int argument) try {
  if (argument < 0) throw Problem{7};
  co_return argument;
} catch (const Problem& problem) {
  co_return problem.code + argument + 10;
}

int main() {
  Task ok = compute(3), handled = compute(-1);
  const int result = ok.handle.promise().value * 100 + handled.handle.promise().value;
  ok.handle.destroy();
  handled.handle.destroy();
  return result == 316 ? 0 : 1;
}
