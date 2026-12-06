// CHECKS: f-result g-result h-result
#include "../coverage-checks.h"
// `sizeof` and `alignof` of a namespace's alias template-id whose target is a dependent member
// type: the operand is a type-id ([expr.sizeof], [dcl.ambig.res]/2, [temp.alias], #1815).
namespace n {
template <class T> struct R { using type = T; };
template <class T> using R_t = typename R<T>::type;
namespace m {
template <class T> using Ptr = typename R<T*>::type;
}
}
template <class O> unsigned long f() { return 2 * sizeof(n::R_t<O>); }
template <class O> unsigned long g() { return sizeof(::n::m::Ptr<O>) + alignof(n::R_t<O>); }
template <class O> constexpr unsigned long h = sizeof(n::R_t<O>[3]);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result", (f<int>() != 8) ? true : false);
  checks.fail_if("g-result", (g<int>() != sizeof(int*) + alignof(int)) ? true : false);
  checks.fail_if("h-result", (h<short> != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
