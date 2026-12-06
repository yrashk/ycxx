// CHECKS: ri twice scaled
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a lambda in a function template: each specialization has its own closure
// type, and the lambda can use the template parameters ([expr.prim.lambda.closure], [temp.spec],
// [temp.dep]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

template<class T> auto make(T v) {
  return [v](T extra) { return T(v + extra); };
}

template<class T> T twice(T v) {
  auto f = [](T x) -> T { return x + x; };
  return f(v);
}

template<int N> int scaled(int x) {
  return [x] { return x * N; }();
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  auto i = make(3);
  auto l = make(3L);
  static_assert(!same<decltype(i), decltype(l)>::value);
  auto ri = i(4);
  auto rl = l(4);
  static_assert(same<decltype(ri), int>::value);
  static_assert(same<decltype(rl), long>::value);
  checks.fail_if("ri", (ri != 7 || rl != 7) ? true : false);
  checks.fail_if("twice", (twice(21) != 42 || twice(2L) != 4L) ? true : false);
  checks.fail_if("scaled", (scaled<3>(5) != 15 || scaled<4>(5) != 20) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
