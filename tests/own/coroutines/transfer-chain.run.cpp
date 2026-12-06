// Symmetric transfer is a tail call ([expr.await]/5.1, #318): a million coroutines resuming each
// other through their final awaiters would need a million stack frames without it. ycxx makes
// it a tail call at every optimization level; GCC 16.2 does from -O2 only.
// XFAIL: gcc GCC 16.2 at -O0 and -O1 does not make symmetric transfer a tail call
// STDOUT: chain of 1000000: sum 500000500000
#include <coroutine>
#include <cstdio>

// Each link, resumed, adds its number and transfers to the next; the last returns to main.
struct Link {
  struct promise_type {
    std::coroutine_handle<> next = std::noop_coroutine();
    Link get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    struct Final {
      bool await_ready() noexcept { return false; }
      std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept { return h.promise().next; }
      void await_resume() noexcept {}
    };
    Final final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

long long sum = 0;
Link link(long long n) {
  sum += n;
  co_return;
}

// Addresses, not handles: ycxx would initialize an array of handles one element at a time (#370).
constexpr int count = 1000000;
void* links[count];
using Handle = std::coroutine_handle<Link::promise_type>;

int main() {
  for (int i = 0; i < count; ++i) links[i] = link(i + 1).h.address();
  for (int i = 0; i + 1 < count; ++i) Handle::from_address(links[i]).promise().next = Handle::from_address(links[i + 1]);
  Handle::from_address(links[0]).resume();
  std::printf("chain of %d: sum %lld\n", count, sum);
  for (int i = 0; i < count; ++i) Handle::from_address(links[i]).destroy();
}
