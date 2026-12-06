// [dcl.fct.def.coroutine]/14: when promise.unhandled_exception() exits via an exception, the
// coroutine is suspended at a final suspend point and the exception goes on to the resumer, the
// handled one ending with its catch ([except.handle]). done() is then true, and destroy()
// destroys the promise and the parameter copies and frees the frame. GCC and Clang agree (#318).
// REQUIRES: linux
// PARITY: #1930
// STDOUT-CHECKS: unhandled-rethrows*9 unhandled-throws-another*9
// STDOUT: -- rethrow
// STDOUT: ~local
// STDOUT: unhandled_exception
// STDOUT: resumer caught 12, live 1
// STDOUT: live 0, done 1
// STDOUT: ~promise
// STDOUT: ~copy 2
// STDOUT: ~copy 1
// STDOUT: free
// STDOUT: -- new exception
// STDOUT: ~local
// STDOUT: unhandled_exception
// STDOUT: resumer caught 20, live 1
// STDOUT: live 0, done 1
// STDOUT: ~promise
// STDOUT: ~copy 2
// STDOUT: ~copy 1
// STDOUT: free
#include <coroutine>
#include <cstdio>
#include <cstdlib>
#define P(...) std::printf(__VA_ARGS__)

int live = 0;  // exception objects
struct Boom {
  int code;
  explicit Boom(int c) : code(c) { ++live; }
  Boom(const Boom& o) : code(o.code) { ++live; }
  ~Boom() { --live; }
};
struct Arg {
  int id;
  bool copy = false;
  explicit Arg(int i) : id(i) {}
  Arg(const Arg& o) : id(o.id) {}
  Arg(Arg&& o) : id(o.id), copy(true) {}
  ~Arg() {
    if (copy) P("~copy %d\n", id);
  }
};
struct Local {
  ~Local() { P("~local\n"); }
};

int mode = 0;  // 0: unhandled_exception rethrows, 1: it throws another exception
// The frame comes from the global allocation functions; `free` is announced while `tracing` is set.
bool tracing = false;
void* operator new(std::size_t n) {
  return std::malloc(n);
}
void operator delete(void* p) noexcept {
  if (tracing) P("free\n");
  std::free(p);
}
void operator delete(void* p, std::size_t) noexcept { operator delete(p); }

struct R {
  std::coroutine_handle<> h;
  struct promise_type {
    ~promise_type() { P("~promise\n"); }
    R get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept {
      P("final_suspend\n");
      return {};
    }
    void return_void() {}
    void unhandled_exception() {
      P("unhandled_exception\n");
      if (mode == 0) throw;
      throw Boom(20);
    }
  };
};

R co(Arg a, Arg b) {
  Local l;
  co_await std::suspend_always{};
  throw Boom(a.id * 10 + b.id);
}

int main() {
  tracing = true;
  const Arg one(1), two(2);
  for (mode = 0; mode < 2; ++mode) {
    P("-- %s\n", mode == 0 ? "rethrow" : "new exception");
    R r = co(one, two);
    r.h.resume();
    try {
      r.h.resume();
      P("not reached\n");
    } catch (const Boom& b) {
      P("resumer caught %d, live %d\n", b.code, live);
    }
    P("live %d, done %d\n", live, r.h.done() ? 1 : 0);
    r.h.destroy();
  }
}
