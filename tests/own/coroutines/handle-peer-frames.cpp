// Peer of handle-peer.run.cpp, compiled by the oracle Clang with its own <coroutine>: coroutines
// whose frames the test drives through libycxx's std::coroutine_handle. Only C entry points and
// standard-layout promises cross the boundary.
#include <coroutine>
#include <cstdlib>

extern "C" int peer_locals_destroyed = 0;
extern "C" int peer_frames_freed = 0;

struct Local {
  ~Local() { ++peer_locals_destroyed; }
};

template <class Promise>
struct Task {
  void* frame;
};

// A promise of alignment 4: at 16 bytes from the frame, after the resume and destroy pointers.
// Each has a default constructor: GCC and Clang would initialize an aggregate promise from the
// coroutine's arguments.
struct CounterPromise {
  int value = 0;
  int yields = 0;
  CounterPromise() noexcept {}
  Task<CounterPromise> get_return_object() noexcept {
    return {std::coroutine_handle<CounterPromise>::from_promise(*this).address()};
  }
  std::suspend_always initial_suspend() noexcept { return {}; }
  std::suspend_always final_suspend() noexcept { return {}; }
  std::suspend_always yield_value(int v) noexcept {
    value = v;
    ++yields;
    return {};
  }
  void return_void() noexcept {}
  void unhandled_exception() noexcept {}
  static void* operator new(std::size_t n) noexcept { return std::malloc(n); }
  static void operator delete(void* p) noexcept {
    ++peer_frames_freed;
    std::free(p);
  }
};

// A promise of alignment 32: at 32 bytes from the frame. The frame itself comes from storage
// aligned to 64, so the promise is aligned too.
struct alignas(32) WidePromise {
  int value = 0;
  WidePromise() noexcept {}
  Task<WidePromise> get_return_object() noexcept {
    return {std::coroutine_handle<WidePromise>::from_promise(*this).address()};
  }
  std::suspend_always initial_suspend() noexcept { return {}; }
  std::suspend_never final_suspend() noexcept { return {}; }
  void return_value(int v) noexcept { value = v; }
  void unhandled_exception() noexcept {}
  static void* operator new(std::size_t n) noexcept { return std::aligned_alloc(64, (n + 63) / 64 * 64); }
  static void operator delete(void* p) noexcept {
    ++peer_frames_freed;
    std::free(p);
  }
};

template <class Promise, class... Args>
struct std::coroutine_traits<Task<Promise>, Args...> {
  using promise_type = Promise;
};

Task<CounterPromise> counter(int limit) {
  Local local;
  for (int i = 1; i <= limit; ++i) co_yield i * 10;
}

Task<WidePromise> wide(int v) {
  Local local;
  co_return v + 1;
}

extern "C" void* peer_counter(int limit) { return counter(limit).frame; }
extern "C" void* peer_wide(int v) { return wide(v).frame; }
