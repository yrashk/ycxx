// CHECKS: one-a two-a swapped-a
#include "../coverage-checks.h"
// #1400 (review): a mem-initializer-id that is a constructor template's type parameter names a
// concrete base only in each specialization ([temp.dep.type], [class.base.init]): the definition
// must not default-initialize the class's bases, which here have no default constructor. A pack
// of them expands to one mem-initializer per base ([temp.variadic]).
// EXIT: 0
struct A { int a; A(int x) : a(x) {} };
struct B { int b; B(int x) : b(x) {} };
struct One : A { template<class T> One(T t) : T(t) {} };
struct Two : A, B { template<class... Ts> Two(Ts... ts) : Ts(ts)... {} };
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  One one(A(4));
  checks.fail_if("one-a", (one.a != 4) ? true : false);
  Two two(A(1), B(2));
  checks.fail_if("two-a", (two.a != 1 || two.b != 2) ? true : false);
  Two swapped(B(5), A(6));
  checks.fail_if("swapped-a", (swapped.a != 6 || swapped.b != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
