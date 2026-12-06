// A noexcept coroutine ([except.spec]): ycxx takes noexcept to be the call's, the ramp's. An
// exception that leaves unhandled_exception() after the coroutine first suspended goes on to the
// resumer ([dcl.fct.def.coroutine]/14), as in GCC 16.2; Clang 23 calls std::terminate. Which
// reading the draft takes waits for #2818 (docs/compatibility.toml,
// coroutine-noexcept-resumption).
// XFAIL: clang Clang 23 terminates in a noexcept coroutine's resumption (#2818)
// STDOUT: ~local
// STDOUT: unhandled_exception
// STDOUT: resumer caught 7, done 1
// STDOUT: ~promise
// REQUIRES: linux
// PARITY: #1930
#include <coroutine>
#include <cstdio>
#define P(...) std::printf(__VA_ARGS__)

struct Boom {
  int code;
};
struct Local {
  ~Local() { P("~local\n"); }
};
struct R {
  std::coroutine_handle<> h;
  struct promise_type {
    ~promise_type() { P("~promise\n"); }
    R get_return_object() noexcept { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {
      P("unhandled_exception\n");
      throw;
    }
  };
};

R co() noexcept {
  Local l;
  throw Boom{7};
  co_return;
}

int main() {
  R r = co();
  try {
    r.h.resume();
  } catch (const Boom& b) {
    P("resumer caught %d, done %d\n", b.code, r.h.done() ? 1 : 0);
  }
  r.h.destroy();
}
