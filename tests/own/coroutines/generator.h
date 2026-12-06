// A minimal generator the coroutine tests share (#318): yield_value keeps a pointer to the
// yielded object while the coroutine is suspended, as std::generator does.
#include <coroutine>

template <class T>
struct Generator {
  struct promise_type {
    const T* current = nullptr;
    Generator get_return_object() { return Generator{std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    std::suspend_always yield_value(const T& v) noexcept {
      current = &v;
      return {};
    }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
  explicit Generator(std::coroutine_handle<promise_type> h) : h(h) {}
  Generator(Generator&& o) noexcept : h(o.h) { o.h = {}; }
  ~Generator() {
    if (h) h.destroy();
  }
  bool next() {
    h.resume();
    return !h.done();
  }
  const T& value() const { return *h.promise().current; }
};
