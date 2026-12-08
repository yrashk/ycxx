// CHECKS: first-local-alias second-local-alias long-specialization char-specialization
#include "../coverage-checks.h"
// A lambda in `decltype` in a member alias of a local class (#1549): its closure type is in the
// class, in the function's <local-name>, and each function's is its own.
template <class F>
int call() {
  return F{}();
}
int f() {
  struct L {
    using c = decltype([] { return 1; });
  };
  return call<L::c>();
}
int g() {
  struct L {
    using c = decltype([] { return 2; });
  };
  return call<L::c>();
}
template <class T>
int t() {
  struct L {
    using c = decltype([] { return int(sizeof(T)); });
  };
  return call<typename L::c>();
}
int main() {
  ycxx_test::Checks<4> checks;
  checks.check("first-local-alias", f() == 1);
  checks.check("second-local-alias", g() == 2);
  checks.check("long-specialization", t<long>() == int(sizeof(long)));
  checks.check("char-specialization", t<char>() == 1);
  checks.report();
  return checks.passed() ? 0 : 1;
}
