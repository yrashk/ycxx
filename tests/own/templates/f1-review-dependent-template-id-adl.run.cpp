// CHECKS: f-result-2 f-result-1
#include "../coverage-checks.h"
// ζ f1 (#88), from the step's review: a call of a template-id with a dependent argument is a
// dependent call, so its instantiation adds argument-dependent lookup ([temp.dep.general]/2,
// [temp.dep.candidate]): A::h is a better match than ::h.
// EXIT: 0
template<class T> int h(const void*) { return 1; }
template<class T> int f(T* t) { return h<T>(t); }
namespace A {
struct B {};
template<class T> int h(B*) { return 2; }
}
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  A::B b;
  checks.fail_if("f-result-2", (f(&b) != 2) ? true : false);
  int i = 0;
  checks.fail_if("f-result-1", (f(&i) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
