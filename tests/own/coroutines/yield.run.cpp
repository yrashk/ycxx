// co_yield ([expr.yield]): `co_await promise.yield_value(e)`. The operand is an
// assignment-expression or a braced-init-list, yield_value takes it by reference here, so the
// promise can point at the yielded object while the coroutine is suspended, as std::generator
// does. The yield's awaiter may resume at once (suspend_never) or suspend, and the result of
// await_resume is the yield-expression's value (#318).
// STDOUT-CHECKS: fibonacci braced-operand await-result
// STDOUT: 1 1 2 3 5 8 13 21
// STDOUT: pair 1,2 pair 3,4
// STDOUT: resumed with 10, then 20, total 30
#include <coroutine>
#include <cstdio>
#include <utility>

template <class T>
struct Generator {
  struct promise_type {
    const T* current = nullptr;
    Generator get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    std::suspend_always yield_value(const T& v) noexcept {
      current = &v;
      return {};
    }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
  bool next() {
    h.resume();
    return !h.done();
  }
  const T& value() const { return *h.promise().current; }
  ~Generator() { h.destroy(); }
};

Generator<long> fibonacci(int n) {
  long a = 1, b = 1;
  for (int i = 0; i < n; ++i) {
    co_yield a;
    a = std::exchange(b, a + b);
  }
}

struct Pair {
  int x, y;
};
Generator<Pair> pairs() {
  co_yield {1, 2};
  co_yield Pair{3, 4};
}

// yield_value's awaiter returns what the resumer stored: the value of the yield-expression.
struct Accumulator {
  struct promise_type {
    int sent = 0, total = 0;
    struct Receive {
      promise_type* p;
      bool await_ready() noexcept { return false; }
      void await_suspend(std::coroutine_handle<>) noexcept {}
      int await_resume() noexcept { return p->sent; }
    };
    Accumulator get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    Receive yield_value(int total) noexcept {
      this->total = total;
      return {this};
    }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

Accumulator accumulate() {
  int total = 0;
  for (;;) {
    const int got = co_yield total;
    total += got;
    std::printf(total == got ? "resumed with %d" : ", then %d", got);
  }
}

int main() {
  Generator<long> f = fibonacci(8);
  const char* sep = "";
  while (f.next()) {
    std::printf("%s%ld", sep, f.value());
    sep = " ";
  }
  std::printf("\n");
  Generator<Pair> p = pairs();
  while (p.next()) std::printf("%spair %d,%d", p.value().x == 1 ? "" : " ", p.value().x, p.value().y);
  std::printf("\n");
  Accumulator a = accumulate();
  a.h.promise().sent = 10;
  a.h.resume();
  a.h.promise().sent = 20;
  a.h.resume();
  std::printf(", total %d\n", a.h.promise().total);
  a.h.destroy();
}
