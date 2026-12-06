// A function becomes a coroutine at its first co_await or co_return ([dcl.fct.def.coroutine]/1):
// the promise type comes from std::coroutine_traits, an await-expression has the type and value
// category of await_resume() ([expr.await]/4), whatever await_suspend returns (void, bool or a
// coroutine_handle), and co_return calls return_value or return_void ([stmt.return.coroutine],
// #318).
#include "task.h"

template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

Task values(int n) {
  auto a = co_await Ready{};
  static_assert(same<decltype(a), int>);
  Maybe m;
  auto b = co_await m;  // an lvalue awaiter
  static_assert(same<decltype(b), long>);
  int& c = co_await Transfer{};
  c += n;
  co_return a + int(b) + c;
}

Void nothing() {
  co_await Ready{};
  co_return;
}

Void void_operand() { co_return (void)0; }  // a void operand calls return_void

struct Braced {
  int x, y;
};
struct BracedTask {
  struct promise_type {
    BracedTask get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_value(Braced) {}
    void unhandled_exception() {}
  };
};
BracedTask braced() { co_return {1, 2}; }

// The first keyword can come after other statements.
Task late(int n) {
  int twice = n * 2;
  if (twice > 3) co_return twice;
  co_return co_await Ready{};
}

// A static member function and a non-static one: the object parameter comes first in
// coroutine_traits ([dcl.fct.def.coroutine]/3).
struct S {
  static Task make() { co_return 1; }
  Task member(int k) { co_return k + m; }
  int m = 0;
};

int main() {}
