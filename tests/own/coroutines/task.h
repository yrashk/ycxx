// A minimal lazy task and the awaiters the coroutine tests share (#318).
#include <coroutine>

struct Task {
  struct promise_type {
    int value = 0;
    Task get_return_object() { return Task{std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_value(int v) { value = v; }
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

struct Void {
  struct promise_type {
    Void get_return_object() { return {}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_never final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
};

// await_suspend returning void, bool and a handle ([expr.await]/3).
struct Ready {
  bool await_ready() { return true; }
  void await_suspend(std::coroutine_handle<>) {}
  int await_resume() { return 7; }
};
struct Maybe {
  bool await_ready() { return false; }
  bool await_suspend(std::coroutine_handle<>) { return false; }
  long await_resume() { return 8; }
};
struct Transfer {
  bool await_ready() { return false; }
  std::coroutine_handle<> await_suspend(std::coroutine_handle<Task::promise_type>) { return std::noop_coroutine(); }
  int& await_resume() {
    static int i = 9;
    return i;
  }
};
