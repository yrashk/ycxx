// `operator co_await` as a member and at namespace scope, declared and defined, followed by each
// kind of item that can come next ([over.oper.general], [class.mem.general]): the item splitter
// must end the operator's item and keep the next one whole (AGENTS.md, #318).
// STDOUT: 1 2 3 4 5 6 7 8 9 10 11
#include <coroutine>
#include <cstdio>

struct Now {
  int v;
  bool await_ready() noexcept { return true; }
  void await_suspend(std::coroutine_handle<>) noexcept {}
  int await_resume() noexcept { return v; }
};

struct A {
  Now operator co_await() const { return {1}; }
  int data = 2;
};
struct B {
  Now operator co_await() const;
  int f() const { return 3; }
};
Now B::operator co_await() const { return {f()}; }
struct C {
  Now operator co_await() const { return {4}; }
  using type = int;
  type t = 0;
};
struct D {
  Now operator co_await() const { return {5}; }
  struct Inner {
    int v = 6;
  } inner;
};
struct E {
  Now operator co_await() const& { return {7}; }
  Now operator co_await() && { return {8}; }
};
struct F {
  Now operator co_await() const noexcept { return {9}; }
  template <class T>
  T get() const { return T{10}; }
  static_assert(sizeof(int) >= 2);
};
struct G {
  int v;
};
Now operator co_await(G g);
int after_declaration = 11;
Now operator co_await(G g) { return {g.v}; }
static_assert(true);

struct Task {
  struct promise_type {
    Task get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

Task run() {
  const A a;
  const int a1 = co_await a;
  const D d;
  const E e{};  // #2695: `const E e;` is valid
  const F f{};
  const int c4 = co_await C{};
  const int d5 = co_await d;
  const int e7 = co_await e;
  const int e8 = co_await E{};
  const int f9 = co_await f;
  std::printf("%d %d %d %d %d %d %d %d %d %d %d\n", a1, a.data, co_await B{}, c4, d5, d.inner.v, e7, e8, f9,
              f.get<int>(), co_await G{after_declaration});
}

int main() { run(); }
