// A lambda's function call operator is an implicit object member function, so its object
// parameter, the closure, comes first: in coroutine_traits<R, Closure const&, P...>
// (Closure& for a mutable lambda, nothing for a static one), and as q1 among the promise
// constructor's arguments ([dcl.fct.def.coroutine]/3-5). Clang passes only the other parameters
// to the promise's constructor (docs/compatibility.toml, coroutine-lambda-promise-arguments).
// XFAIL: clang Clang 23 does not pass the closure to a lambda's promise constructor
// STDOUT-CHECKS: traits-arguments promise-closure-argument
// STDOUT: traits: lambda 2, mutable 2, static 1
// STDOUT: promise constructed from the closure and 5: 1
#include <coroutine>
#include <cstdio>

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

int main() {
  auto l = [](int) -> R { co_return; };
  auto m = [](int) mutable -> R { co_return; };
  auto s = [](int) static -> R { co_return; };
  std::printf("traits: lambda %d, mutable %d, static %d\n", l(1).traits_args, m(1).traits_args, s(1).traits_args);
  auto probe = [](int) -> Probe { co_return; };
  Probe p = probe(5);
  std::printf("promise constructed from the closure and 5: %d\n", p.h.promise().from_closure);
  p.h.destroy();
}
