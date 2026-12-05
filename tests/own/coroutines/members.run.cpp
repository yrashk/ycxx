// A member function and an inline function can be coroutines ([dcl.fct.def.coroutine]/1): the
// ramp of an inline coroutine has vague linkage, and its resume and destroy functions are local
// to the unit, so every unit that emits the ramp has its own (#318). The promise of a member
// coroutine is found from the class type, then the parameters ([dcl.fct.def.coroutine]/4).
// STDOUT: member 11, inline 6, const member 13
#include <coroutine>
#include <cstdio>

struct Gen {
  struct promise_type {
    int v = 0;
    Gen get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_value(int x) { v = x; }
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
  int run() {
    while (!h.done()) h.resume();
    const int v = h.promise().v;
    h.destroy();
    return v;
  }
};

struct Maker {
  int base;
  Gen make(int k) {
    co_await std::suspend_always{};
    co_return base + k;
  }
  Gen make_const(int k) const {
    co_await std::suspend_always{};
    co_return base + k + 2;
  }
};

inline Gen twice(int k) {
  co_await std::suspend_always{};
  co_return 2 * k;
}

int main() {
  Maker m{10};
  const int a = m.make(1).run();
  const int b = twice(3).run();
  const int c = m.make_const(1).run();
  std::printf("member %d, inline %d, const member %d\n", a, b, c);
}
