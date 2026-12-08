// The frame's allocation without a promise operator new ([dcl.fct.def.coroutine]/9-12): the
// global operator new gets the frame's size, and the promise is 16 bytes into the frame (#318).
// promise-allocation.run.cpp covers the promise's own operator new.
// STDOUT: global: promise at 16, value 42
#include <coroutine>
#include <cstdio>

struct Plain {
  struct promise_type {
    long v = 0;
    Plain get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_value(long x) { v = x; }
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

Plain plain(long a, long b) { co_return a * b; }

int main() {
  Plain p = plain(6, 7);
  p.h.resume();
  std::printf("global: promise at %td, value %ld\n",
              reinterpret_cast<char*>(&p.h.promise()) - static_cast<char*>(p.h.address()), p.h.promise().v);
  p.h.destroy();
}
