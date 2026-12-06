// Peer of interop.run.cpp, compiled by the oracle Clang with its own <coroutine>: links of the
// mixed chain, and functions that drive and destroy the test's frames through Clang's
// std::coroutine_handle. Only C entry points and standard-layout promises cross the boundary.
#include <coroutine>

extern "C" long peer_sum = 0;

struct PeerLink {
  void* frame;
};

struct LinkPromise {
  void* next = nullptr;  // the frame the final awaiter transfers to, or none
  PeerLink get_return_object() noexcept { return {std::coroutine_handle<LinkPromise>::from_promise(*this).address()}; }
  std::suspend_always initial_suspend() noexcept { return {}; }
  struct Final {
    bool await_ready() noexcept { return false; }
    std::coroutine_handle<> await_suspend(std::coroutine_handle<LinkPromise> h) noexcept {
      void* next = h.promise().next;
      return next ? std::coroutine_handle<>::from_address(next) : std::noop_coroutine();
    }
    void await_resume() noexcept {}
  };
  Final final_suspend() noexcept { return {}; }
  void return_void() noexcept {}
  void unhandled_exception() noexcept {}
};

template <class... A>
struct std::coroutine_traits<PeerLink, A...> {
  using promise_type = LinkPromise;
};

static PeerLink clang_link(long n) {
  peer_sum += n;
  co_return;
}

extern "C" void* peer_link(long n) { return clang_link(n).frame; }
extern "C" void peer_set_next(void* frame, void* next) {
  std::coroutine_handle<LinkPromise>::from_address(frame).promise().next = next;
}

// Resumes a frame the test compiled until it is done; the number of resumptions.
extern "C" int peer_run(void* frame) {
  auto h = std::coroutine_handle<>::from_address(frame);
  int n = 0;
  while (!h.done()) {
    h.resume();
    ++n;
  }
  return n;
}
extern "C" void peer_destroy(void* frame) { std::coroutine_handle<>::from_address(frame).destroy(); }
