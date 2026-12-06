// CHECKS: select-1 select-2 select-3 select-4
#include "../coverage-checks.h"
// The four substituted bool pairs select four distinct overloads (#209).
// EXIT: 0
template<bool, bool> struct Tag {};

template<class T> using Signature = Tag<__is_const(T), __is_volatile(T)>;

int select(Signature<const volatile int*>*) { return 1; }
int select(Signature<int* const>*) { return 2; }
int select(Signature<const int* volatile>*) { return 3; }
int select(Signature<const volatile int>*) { return 4; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Tag<false, false>* unqualified = nullptr;
  Tag<true, false>* const_only = nullptr;
  Tag<false, true>* volatile_only = nullptr;
  Tag<true, true>* const_volatile = nullptr;

  checks.fail_if("select-1", (select(unqualified) != 1) ? true : false);
  checks.fail_if("select-2", (select(const_only) != 2) ? true : false);
  checks.fail_if("select-3", (select(volatile_only) != 3) ? true : false);
  checks.fail_if("select-4", (select(const_volatile) != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
