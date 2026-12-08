// CHECKS: p-result q-result c-result r-result i-result-3 call-char i-result-11
#include "../coverage-checks.h"
// ι (#313): a function template in the overload set is specialized by deducing its template
// arguments from the target type, the return type included ([over.over], [temp.deduct.funcaddr]).
// EXIT: 0
template <class T> int size_of(T) { return static_cast<int>(sizeof(T)); }

template <class R, class A> R convert(A a) { return a; }

template <class T> T id(T v) { return v; }

int call_char(int (*fn)(char)) { return fn('x'); }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int (*p)(double) = size_of;
  checks.fail_if("p-result", (p(1.5) != static_cast<int>(sizeof(double))) ? true : false);
  int (*q)(char) = &size_of;
  checks.fail_if("q-result", (q('a') != 1) ? true : false);
  // R comes from the target's return type, A from its parameter.
  long (*c)(int) = convert;
  checks.fail_if("c-result", (c(7) != 7L) ? true : false);
  int (&r)(short) = convert;
  checks.fail_if("r-result", (r(9) != 9) ? true : false);
  // Different targets make different specializations.
  int (*i)(int) = id;
  long (*l)(long) = id;
  checks.fail_if("i-result-3", (i(3) != 3 || l(4L) != 4L) ? true : false);
  // A parameter and an assignment are targets too.
  checks.fail_if("call-char", (call_char(size_of) != 1) ? true : false);
  i = &id;
  checks.fail_if("i-result-11", (i(11) != 11) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
