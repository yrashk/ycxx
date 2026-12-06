// A lambda's function call operator is an implicit object member function, so its object
// parameter, the closure, comes first: in coroutine_traits<R, Closure const&, P...>
// (Closure& for a mutable lambda, nothing for a static one), and as q1 among the promise
// constructor's arguments ([dcl.fct.def.coroutine]/3-5). Clang passes only the other parameters
// to the promise's constructor (docs/compatibility.toml, coroutine-lambda-promise-arguments).
// CHECKS: traits-arguments promise-closure-argument
// CHECK-XFAIL: promise-closure-argument clang #318 Clang 23 leaves the closure out
#include "../coverage-checks.h"
#include <coroutine>

struct R {
  int traits_args;
};
template <int N>
struct P {
  R get_return_object() { return {N}; }
  std::suspend_never initial_suspend() noexcept { return {}; }
  std::suspend_never final_suspend() noexcept { return {}; }
  void return_void() {}
  void unhandled_exception() {}
};
namespace std {
template <class... A>
struct coroutine_traits<R, A...> {
  using promise_type = P<sizeof...(A)>;
};
}  // namespace std

struct Probe {
  struct promise_type {
    int from_closure = 0;
    // Viable only with the closure first. (#2696: a constraint on the closure type fails.)
    template <class Closure>
    promise_type(const Closure&, int k) : from_closure(k == 5) {}
    promise_type(int) {}
    Probe get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

using Coverage = ycxx_test::Checks<2>;

static void exercise(Coverage& checks) {
  auto l = [](int) -> R { co_return; };
  auto m = [](int) mutable -> R { co_return; };
  auto s = [](int) static -> R { co_return; };
  checks.check("traits-arguments", l(1).traits_args == 2 && m(1).traits_args == 2 && s(1).traits_args == 1);
  auto probe = [](int) -> Probe { co_return; };
  Probe p = probe(5);
  checks.check("promise-closure-argument", p.h.promise().from_closure == 1);
  p.h.destroy();
}

int main() {
  Coverage checks;
  exercise(checks);
  checks.report();
  return checks.passed() ? 0 : 1;
}
