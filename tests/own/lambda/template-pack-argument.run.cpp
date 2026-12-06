// CHECKS: ap-result ap-auto-result s-v forward-all
#include "../coverage-checks.h"
// #1856: a lambda whose template-head declares a pack (`[]<class... U>(U... xs)`) can be an argument
// of a call: its own packs are expanded within it ([temp.variadic]/5), not in the enclosing
// argument. libycxx `uninitialized_construct_using_allocator` (`ycxx/core/tuple.hpp`) passes one
// to `std::apply`.
template <class F> int ap(F f) { return f(3, 4); }
int ap_auto(auto f) { return f(5, 6); }
struct S {
  int v;
  template <class F> S(F f) : v(f(1, 2)) {}
};
template <class F, class... A> int apply(F f, A... a) { return f(a...); }
template <class... T> int forward_all(T... ts) {
  return apply([]<class... U>(U... xs) { return (0 + ... + xs); }, ts...);
}
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("ap-result", (ap([]<class... U>(U... xs) { return (0 + ... + xs); }) != 7) ? true : false);
  checks.fail_if("ap-auto-result", (ap_auto([]<class... U>(U... xs) { return int(sizeof...(U)) * (1 * ... * xs); }) != 60) ? true : false);
  S s([]<class... U>(U... xs) { return (0 + ... + xs); });
  checks.fail_if("s-v", (s.v != 3) ? true : false);
  const int final_status = forward_all(1, 2, 3) == 6 ? 0 : 4;
  checks.check("forward-all", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
