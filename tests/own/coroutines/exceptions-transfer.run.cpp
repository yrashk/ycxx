// A's initial await_suspend returns B's handle, a symmetric transfer ([expr.await]/5.1.3), and B
// throws; B's unhandled_exception() rethrows, so the exception leaves B's resumption, which runs
// in A's place, and reaches A's caller through A's ramp. A is suspended at its initial suspend
// point, its await_suspend having returned: its frame is its handle's, not the ramp's
// ([dcl.fct.def.coroutine]/5, /11). The ramp destroys only its returned object, and an owning
// result destroys A's frame once. GCC 16.2 agrees (#318, #2811's review). Clang 23 does not
// destroy the returned object (#2607).
// CHECKS: frame-kept frame-destroyed-later result-destroyed owner-destroys-once
// CHECK-XFAIL: result-destroyed clang #2607 Clang 23 does not destroy the ramp's returned object
// CHECK-XFAIL: owner-destroys-once clang #2607 Clang 23 does not destroy the ramp's returned object
// REQUIRES: linux
// PARITY: #1930
#include "../coverage-checks.h"
#include <coroutine>

struct Boom {
  int code;
};
std::coroutine_handle<> b_handle;
struct B {
  struct promise_type {
    B get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() { throw; }
  };
  std::coroutine_handle<promise_type> h;
};
B bco() {
  throw Boom{7};
  co_return;
}

int a_promises = 0, a_promises_destroyed = 0, results_destroyed = 0;
std::coroutine_handle<> a_handle;
template <bool Owning>
struct A {
  struct promise_type {
    promise_type() { ++a_promises; }
    ~promise_type() {
      --a_promises;
      ++a_promises_destroyed;
    }
    A get_return_object() {
      a_handle = std::coroutine_handle<promise_type>::from_promise(*this);
      return {std::coroutine_handle<promise_type>::from_promise(*this)};
    }
    struct Init {
      bool await_ready() { return false; }
      std::coroutine_handle<> await_suspend(std::coroutine_handle<>) { return b_handle; }
      void await_resume() {}
    };
    Init initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
  ~A() {
    ++results_destroyed;
    if (Owning) h.destroy();
  }
};
template <bool Owning>
A<Owning> aco(int) {
  co_return;
}

template <bool Owning>
int run() {
  B b = bco();
  b_handle = b.h;
  a_promises = a_promises_destroyed = results_destroyed = 0;
  int caught = 0;
  try {
    A<Owning> a = aco<Owning>(1);
  } catch (Boom x) {
    caught = x.code;
  }
  b.h.destroy();
  return caught;
}

using Coverage = ycxx_test::Checks<4>;

int main() {
  Coverage checks;
  // A result that does not own the frame: the frame outlives the ramp, and its handle destroys it.
  const int caught = run<false>();
  checks.check("frame-kept", caught == 7 && a_promises == 1 && a_promises_destroyed == 0 && !a_handle.done());
  a_handle.destroy();
  checks.check("frame-destroyed-later", a_promises == 0 && a_promises_destroyed == 1);
  checks.check("result-destroyed", results_destroyed == 1);
  // An owning result: its destructor destroys the frame, once.
  const int owner_caught = run<true>();
  checks.check("owner-destroys-once",
               owner_caught == 7 && results_destroyed == 1 && a_promises == 0 && a_promises_destroyed == 1);
  checks.report();
}
