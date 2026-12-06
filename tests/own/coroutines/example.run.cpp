// The example of #318: a coroutine that suspends at its start, runs to `co_return 7` when
// resumed, and keeps its frame, and the promise in it, until destroyed
// ([dcl.fct.def.coroutine], [stmt.return.coroutine]).
#include <coroutine>
struct T { struct promise_type { int v = 0; T get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
  std::suspend_always initial_suspend() { return {}; } std::suspend_always final_suspend() noexcept { return {}; }
  void return_value(int x) { v = x; } void unhandled_exception() {} };
  std::coroutine_handle<promise_type> h; };
T co() { co_return 7; }
int main() { T t = co(); t.h.resume(); int v = t.h.promise().v; t.h.destroy(); return v == 7 ? 0 : 1; }
