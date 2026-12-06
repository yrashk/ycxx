// CHECKS: select-37 select-37-2
#include "../coverage-checks.h"
// #1226: dependent type transforms of T and T* give the two overloads distinct names.
// XFAIL: gcc GCC 16 rejects __remove_cv in function template signatures.
// EXIT: 0
template<class T> int select(__remove_cv(T)* p) { return *p + 1; }
template<class T> int select(__remove_cv(T*)* p) { return **p + 2; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int ordinary = 36;
  const volatile int qualified = 35;
  const volatile int* address = &qualified;
  checks.check("select-37", bool(select<const volatile int>(&ordinary) == 37));
  checks.check("select-37-2", bool(select<const volatile int>(&address) == 37));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
