// CHECKS: f-result p-result
#include "../coverage-checks.h"
// A lambda in `decltype` in a function template's trailing return type (#1549,
// [expr.prim.lambda.general]/3, [temp.deduct]/7): each specialization's closure type is its own.
template <class A, class B>
struct same {
  static constexpr bool value = false;
};
template <class A>
struct same<A, A> {
  static constexpr bool value = true;
};
template <class T>
auto f(T t) -> decltype([] { return T{}; }()) {
  return t + 1;
}
template <class T>
auto p(T& t) -> decltype([] { return static_cast<T*>(nullptr); }()) {
  return &t;
}
static_assert(same<decltype(f(1)), int>::value && same<decltype(f(1.0)), double>::value);
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int i = 0;
  checks.fail_if("f-result", (f(41) != 42 || f(1.5) != 2.5) ? true : false);
  const int final_status = p(i) == &i ? 0 : 2;
  checks.check("p-result", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
