// [dcl.fct.def.coroutine]/10: when the promise type declares
// get_return_object_on_allocation_failure, the frame's allocation reports failure by returning
// null, and the coroutine then returns T::get_return_object_on_allocation_failure()'s result
// without running. The promise's own operator new must be non-throwing; without one, the global
// `operator new(size_t, const std::nothrow_t&)` allocates.
// STDOUT-CHECKS: own-failure*2 own-success big-result-failure*2 global-nothrow
// STDOUT: failure 1
// STDOUT: own=0 ran=0
// STDOUT: own=1 ran=1
// STDOUT: failure 2
// STDOUT: big=-1 ran=1
// STDOUT: global=7 ran=2
#include <coroutine>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <new>

bool fail_next = true;
int ran, failures;

struct Own {
  int ok;
  struct promise_type {
    static void* operator new(std::size_t n) noexcept { return fail_next ? nullptr : std::malloc(n); }
    static void operator delete(void* p) { std::free(p); }
    static Own get_return_object_on_allocation_failure() {
      std::printf("failure %d\n", ++failures);
      return Own{0};
    }
    Own get_return_object() { return Own{1}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
Own own(int) {
  ++ran;
  co_return;
}

// A result larger than two registers, returned through memory.
struct Big {
  long v[4];
  struct promise_type {
    static void* operator new(std::size_t n) noexcept { return fail_next ? nullptr : std::malloc(n); }
    static void operator delete(void* p) { std::free(p); }
    static Big get_return_object_on_allocation_failure() {
      std::printf("failure %d\n", ++failures);
      return Big{{-1, -1, -1, -1}};
    }
    Big get_return_object() { return Big{{1, 2, 3, 4}}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
Big big() {
  ++ran;
  co_return;
}

// No operator new of its own: the global nothrow form, which succeeds here.
struct Global {
  int x;
  struct promise_type {
    static Global get_return_object_on_allocation_failure() { return Global{-1}; }
    Global get_return_object() { return Global{7}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};
Global global() {
  ++ran;
  co_return;
}

int main() {
  int r = own(1).ok;
  std::printf("own=%d ran=%d\n", r, ran);
  fail_next = false;
  r = own(2).ok;
  std::printf("own=%d ran=%d\n", r, ran);
  fail_next = true;
  long b = big().v[0];
  std::printf("big=%ld ran=%d\n", b, ran);
  r = global().x;
  std::printf("global=%d ran=%d\n", r, ran);
}
