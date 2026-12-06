// STDOUT-CHECKS: peer-resumption peer-destruction symmetric-transfer-across-compilers
// Coroutines compiled by the compiler under test and by the oracle Clang (interop-peer.cpp) share
// one frame ABI (#318): Clang's std::coroutine_handle resumes and destroys this test's frames,
// and a chain alternating between this test's and Clang's coroutines transfers control through
// their final awaiters, in both directions, as tail calls.
// PEER: interop-peer.cpp
// STDOUT: Clang resumed it 4 times: steps 3, destroyed 1
// STDOUT: Clang destroyed it at a suspension: destroyed 2
// STDOUT: mixed chain of 200000: sum 20000100000, peer part 10000100000
#include <coroutine>
#include <cstdio>

extern "C" long peer_sum;
extern "C" void* peer_link(long n);
extern "C" void peer_set_next(void* frame, void* next);
extern "C" int peer_run(void* frame);
extern "C" void peer_destroy(void* frame);

int destroyed = 0;
struct Local {
  ~Local() { ++destroyed; }
};

struct Steps {
  struct promise_type {
    Steps get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

int steps = 0;
Steps step(int n) {
  Local l;
  for (int i = 0; i < n; ++i) {
    ++steps;
    co_await std::suspend_always{};
  }
}

// The same promise layout as the peer's links: the frame to transfer to at the end, or none.
struct Link {
  struct promise_type {
    void* next = nullptr;
    Link get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    struct Final {
      bool await_ready() noexcept { return false; }
      std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept {
        void* next = h.promise().next;
        if (next) return std::coroutine_handle<>::from_address(next);  // not `?:` yet (#2678)
        return std::noop_coroutine();
      }
      void await_resume() noexcept {}
    };
    Final final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

long sum = 0;
Link link(long n) {
  sum += n;
  co_return;
}

constexpr long count = 200000;
void* frames[count];

int main() {
  Steps s = step(3);
  int resumed = peer_run(s.h.address());
  std::printf("Clang resumed it %d times: steps %d, destroyed %d\n", resumed, steps, destroyed);
  s.h.destroy();
  Steps t = step(5);
  t.h.resume();
  t.h.resume();
  peer_destroy(t.h.address());
  std::printf("Clang destroyed it at a suspension: destroyed %d\n", destroyed);

  // Odd links are Clang's.
  for (long i = 0; i < count; ++i) frames[i] = i % 2 ? peer_link(i + 1) : link(i + 1).h.address();
  for (long i = 0; i + 1 < count; ++i) {
    if (i % 2) peer_set_next(frames[i], frames[i + 1]);
    else std::coroutine_handle<Link::promise_type>::from_address(frames[i]).promise().next = frames[i + 1];
  }
  std::coroutine_handle<>::from_address(frames[0]).resume();
  std::printf("mixed chain of %ld: sum %ld, peer part %ld\n", count, sum + peer_sum, peer_sum);
  for (long i = 0; i < count; ++i) std::coroutine_handle<>::from_address(frames[i]).destroy();
}
