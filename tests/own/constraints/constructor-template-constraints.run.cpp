// CHECKS: a-k b-k c-k d-k
#include "../coverage-checks.h"
// #1398: a constructor template whose associated constraints are not satisfied is not a
// candidate ([temp.deduct.general]/5), in an ordinary class and in a class template whose
// constraint names both template parameters.
// EXIT: 0
struct S {
  int k;
  template <class U> requires (sizeof(U) > 4) S(U) : k(1) {}
  S(char) : k(2) {}
};

template <class T> struct W {
  int k;
  template <class U> requires (sizeof(U) > sizeof(T)) W(U) : k(1) {}
  W(char) : k(2) {}
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  S a(1);       // int is too small: S(char)
  S b(1L);      // the template
  W<char> c(1);  // 4 > 1: the template
  W<long> d(1);  // 4 > 8 fails: W(char)
  checks.fail_if("a-k", (a.k != 2) ? true : false);
  checks.fail_if("b-k", (b.k != 1) ? true : false);
  checks.fail_if("c-k", (c.k != 1) ? true : false);
  checks.fail_if("d-k", (d.k != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
