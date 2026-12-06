// Where Clang 23 differs from the draft and GCC 16.2 on exceptions in coroutines; ycxx follows
// the draft in every mode (docs/compatibility.toml, coroutine-exceptions):
// - when unhandled_exception() exits via an exception while the ramp runs the coroutine for the
//   first time, the frame stays alive, suspended at a final suspend point
//   ([dcl.fct.def.coroutine]/14); Clang destroys the promise and frees the frame (#2607);
// - an exception from the initial await's await_resume destroys the awaiter, a temporary of the
//   try block's full-expression, before the handler runs ([except.ctor]/1, [except.handle]);
//   Clang runs unhandled_exception() first;
// - destroy() after unhandled_exception() rethrew on a resumption ends no final awaiter, since
//   none was created; Clang destroys one;
// - when the conversion of get_return_object()'s result throws after the coroutine suspended,
//   the frame is its handle's ([dcl.fct.def.coroutine]/7, /11); Clang destroys the promise and
//   frees the frame.
// CHECKS: ramp-frame-kept initial-awaiter-destroyed no-final-awaiter conversion-frame-kept
// CHECK-XFAIL: ramp-frame-kept clang #2607 Clang 23 frees the frame
// CHECK-XFAIL: initial-awaiter-destroyed clang #2607 Clang 23 destroys the awaiter after the handler
// CHECK-XFAIL: no-final-awaiter clang #2607 Clang 23 destroys a final awaiter it never created
// CHECK-XFAIL: conversion-frame-kept clang #2607 Clang 23 frees the suspended coroutine's frame
// REQUIRES: linux
// PARITY: #1930
#include "../coverage-checks.h"
#include <coroutine>

struct Boom {
  int code;
};
int promises = 0;
bool awaiter_alive = false, awaiter_alive_in_handler = true;

std::coroutine_handle<> started;
struct Eager {
  struct promise_type {
    promise_type() { ++promises; }
    ~promise_type() { --promises; }
    Eager get_return_object() {
      started = std::coroutine_handle<promise_type>::from_promise(*this);
      return {};
    }
    std::suspend_never initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() { throw; }
  };
};
Eager eager() {
  throw Boom{1};
  co_return;
}

struct Initial {
  Initial() { awaiter_alive = true; }
  Initial(const Initial&) { awaiter_alive = true; }
  ~Initial() { awaiter_alive = false; }
  bool await_ready() { return true; }
  void await_suspend(std::coroutine_handle<>) {}
  void await_resume() { throw Boom{2}; }
};
struct Resumed {
  struct promise_type {
    Resumed get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    Initial initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() { awaiter_alive_in_handler = awaiter_alive; }
  };
  std::coroutine_handle<promise_type> h;
};
Resumed resumed() { co_return; }

int final_awaiters_destroyed = 0;
struct Lazy {
  struct promise_type {
    Lazy get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() { return {}; }
    struct Final {
      bool await_ready() noexcept { return false; }
      void await_suspend(std::coroutine_handle<>) noexcept {}
      void await_resume() noexcept {}
      ~Final() { ++final_awaiters_destroyed; }
    };
    Final final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() { throw; }
  };
  std::coroutine_handle<promise_type> h;
};
Lazy lazy() {
  throw Boom{3};
  co_return;
}

int converted_promises = 0;
std::coroutine_handle<> converted;
struct Converted;
struct Handle {
  std::coroutine_handle<> h;
};
struct Converted {
  explicit(false) Converted(Handle) { throw Boom{4}; }
  struct promise_type {
    promise_type() { ++converted_promises; }
    ~promise_type() { --converted_promises; }
    Handle get_return_object() {
      converted = std::coroutine_handle<promise_type>::from_promise(*this);
      return {converted};
    }
    std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
Converted conversion() { co_return; }

using Coverage = ycxx_test::Checks<4>;

int main() {
  Coverage checks;
  bool caught = false;
  try {
    eager();
  } catch (const Boom& b) {
    caught = b.code == 1;
  }
  const bool kept = promises == 1 && started.done();
  checks.check("ramp-frame-kept", caught && kept);
  if (kept) started.destroy();

  Resumed r = resumed();
  checks.check("initial-awaiter-destroyed", r.h.done() && !awaiter_alive_in_handler);
  r.h.destroy();

  Lazy l = lazy();
  bool rethrown = false;
  try {
    l.h.resume();
  } catch (const Boom& b) {
    rethrown = b.code == 3;
  }
  l.h.destroy();
  checks.check("no-final-awaiter", rethrown && final_awaiters_destroyed == 0);

  bool conversion_caught = false;
  try {
    conversion();
  } catch (const Boom& b) {
    conversion_caught = b.code == 4;
  }
  const bool frame_kept = converted_promises == 1 && !converted.done();
  checks.check("conversion-frame-kept", conversion_caught && frame_kept);
  if (frame_kept) converted.destroy();
  checks.report();
  return checks.passed() ? 0 : 1;
}
