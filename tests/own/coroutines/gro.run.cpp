// STDOUT-CHECKS: direct-return-object*2 initial-suspend-order*3 returned-object-destruction
// A get_return_object() whose prvalue has the coroutine's return type initializes the returned
// object itself, before initial_suspend, with no move ([dcl.fct.def.coroutine]/7, [dcl.init]);
// GCC and Clang agree (#318).
// STDOUT: gro
// STDOUT: R(h)
// STDOUT: init.ready
// STDOUT: init.suspend
// STDOUT: got
// STDOUT: ~R
#include <coroutine>
#include <cstdio>
#define P(...) std::printf(__VA_ARGS__)

struct R {
  std::coroutine_handle<> h;
  R(std::coroutine_handle<> h) : h(h) { P("R(h)\n"); }
  R(R&& o) : h(o.h) { P("R(R&&)\n"); }
  ~R() { P("~R\n"); }
  struct promise_type {
    R get_return_object() {
      P("gro\n");
      return {std::coroutine_handle<promise_type>::from_promise(*this)};
    }
    struct I {
      bool await_ready() { P("init.ready\n"); return false; }
      void await_suspend(std::coroutine_handle<>) { P("init.suspend\n"); }
      void await_resume() {}
    };
    I initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};

R co() { co_return; }

int main() {
  R r = co();
  P("got\n");
  r.h.destroy();
}
