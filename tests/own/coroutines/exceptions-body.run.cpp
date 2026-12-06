// [dcl.fct.def.coroutine]/5: an exception in the function-body, or from the initial await's
// await_resume once initial-await-resume-called is true, reaches the replacement body's handler
// after the objects created since are destroyed ([except.ctor]/1). It calls
// promise.unhandled_exception(), which keeps the exception here, and the coroutine goes on to its
// final suspend point. An exception from an await_suspend is caught, the coroutine resumed and
// the exception rethrown in it ([expr.await]/5.1). Generators and tasks hand the kept exception
// to their consumer. GCC and Clang agree (#318).
// REQUIRES: linux
// PARITY: #1930
// STDOUT-CHECKS: eager-body*7 lazy-body*8 initial-await-resume*3 await-suspend*5 generator*6 task*8
// STDOUT: -- eager
// STDOUT: local 1
// STDOUT: local 2
// STDOUT: ~local 2
// STDOUT: ~local 1
// STDOUT: unhandled_exception 1
// STDOUT: done 1 error 1
// STDOUT: -- lazy
// STDOUT: local 1
// STDOUT: suspended
// STDOUT: local 2
// STDOUT: ~local 2
// STDOUT: ~local 1
// STDOUT: unhandled_exception 2
// STDOUT: done 1 error 2
// STDOUT: -- initial await_resume
// STDOUT: unhandled_exception 3
// STDOUT: done 1 error 3
// STDOUT: -- await_suspend
// STDOUT: local 1
// STDOUT: ~local 1
// STDOUT: unhandled_exception 4
// STDOUT: done 1 error 4
// STDOUT: -- generator
// STDOUT: local 1
// STDOUT: value 1
// STDOUT: value 2
// STDOUT: ~local 1
// STDOUT: generator threw 5
// STDOUT: -- task
// STDOUT: local 2
// STDOUT: local 3
// STDOUT: ~local 3
// STDOUT: unhandled_exception 6
// STDOUT: ~local 2
// STDOUT: unhandled_exception 106
// STDOUT: done 1 error 106
#include <coroutine>
#include <cstdio>
#define P(...) std::printf(__VA_ARGS__)

struct Boom {
  int code;
};
struct Local {
  int id;
  explicit Local(int i) : id(i) { P("local %d\n", id); }
  ~Local() { P("~local %d\n", id); }
};

// The handler's exception, as unhandled_exception() sees it.
int caught_code() {
  try {
    throw;
  } catch (const Boom& b) {
    return b.code;
  }
}

template <bool Lazy>
struct Task {
  struct promise_type {
    int error = 0;
    std::coroutine_handle<> waiter = std::noop_coroutine();
    Task get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::conditional_t<Lazy, std::suspend_always, std::suspend_never> initial_suspend() { return {}; }
    struct Final {
      bool await_ready() noexcept { return false; }
      std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept {
        return h.promise().waiter;
      }
      void await_resume() noexcept {}
    };
    Final final_suspend() noexcept { return {}; }
    void return_void() { P("return_void\n"); }
    void unhandled_exception() {
      error = caught_code();
      P("unhandled_exception %d\n", error);
    }
  };
  std::coroutine_handle<promise_type> h;
  // Awaiting a lazy task runs it; its kept exception is thrown again in the awaiter.
  bool await_ready() { return false; }
  std::coroutine_handle<> await_suspend(std::coroutine_handle<> w) {
    h.promise().waiter = w;
    return h;
  }
  void await_resume() {
    if (int e = h.promise().error) throw Boom{e + 100};
  }
};

void fail(int code) { throw Boom{code}; }

Task<false> eager() {
  Local a(1);
  {
    Local b(2);
    fail(1);
  }
  co_return;
}

Task<true> lazy() {
  Local a(1);
  co_await std::suspend_always{};
  Local b(2);
  fail(2);
  co_return;
}

struct ThrowingResume {
  bool await_ready() { return true; }
  void await_suspend(std::coroutine_handle<>) {}
  void await_resume() { fail(3); }
};
struct ResumeThrows {
  struct promise_type {
    int error = 0;
    ResumeThrows get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    ThrowingResume initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {
      error = caught_code();
      P("unhandled_exception %d\n", error);
    }
  };
  std::coroutine_handle<promise_type> h;
};
ResumeThrows resume_throws() {
  P("body\n");
  co_return;
}

struct SuspendThrows {
  bool await_ready() { return false; }
  void await_suspend(std::coroutine_handle<>) { fail(4); }
  int await_resume() { return 0; }
};
Task<false> suspend_throws() {
  Local a(1);
  co_await SuspendThrows{};
  P("not reached\n");
}

struct Generator {
  struct promise_type {
    int value = 0, error = 0;
    Generator get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    std::suspend_always yield_value(int v) {
      value = v;
      return {};
    }
    void return_void() {}
    void unhandled_exception() { error = caught_code(); }
  };
  std::coroutine_handle<promise_type> h;
  ~Generator() { h.destroy(); }
  bool next() {
    h.resume();
    if (int e = h.promise().error) throw Boom{e};
    return !h.done();
  }
};
Generator numbers(int fail_after) {
  Local a(1);
  for (int i = 1;; ++i) {
    if (i > fail_after) fail(5);
    co_yield i;
  }
}

Task<true> inner() {
  Local a(3);
  fail(6);
  co_return;
}
Task<true> outer() {
  Local a(2);
  co_await inner();
  P("not reached\n");
}

int main() {
  P("-- eager\n");
  auto e = eager();
  P("done %d error %d\n", e.h.done(), e.h.promise().error);
  e.h.destroy();

  P("-- lazy\n");
  auto l = lazy();
  l.h.resume();
  P("suspended\n");
  l.h.resume();
  P("done %d error %d\n", l.h.done(), l.h.promise().error);
  l.h.destroy();

  P("-- initial await_resume\n");
  auto r = resume_throws();
  P("done %d error %d\n", r.h.done(), r.h.promise().error);
  r.h.destroy();

  P("-- await_suspend\n");
  auto s = suspend_throws();
  P("done %d error %d\n", s.h.done(), s.h.promise().error);
  s.h.destroy();

  P("-- generator\n");
  try {
    Generator g = numbers(2);
    while (g.next()) P("value %d\n", g.h.promise().value);
  } catch (const Boom& b) {
    P("generator threw %d\n", b.code);
  }

  P("-- task\n");
  auto o = outer();
  o.h.resume();
  P("done %d error %d\n", o.h.done(), o.h.promise().error);
  o.h.destroy();
}
