// CHECKS: c-v c-data c-call c-enumerator c-size c-typed i-v i-size i-typed
#include "../coverage-checks.h"
// #356: a default argument of a member function or constructor of a class template is a
// complete-class context, so it names members declared later in the class: a static data
// member, a static member function, an enumerator and a nested type ([class.mem.general],
// [basic.scope.class], [dcl.fct.default], [temp.inst]).
// EXIT: 0
template<class T>
struct Later {
  int v;
  Later(int x = base + limit()) : v(x) {}
  int data(int x = base) { return x; }
  int call(int x = limit()) { return x; }
  int enumerator(int x = two) { return x; }
  int size(int x = sizeof(Inner)) { return x; }
  T typed(T x = T(base) + T(two)) { return x; }

  static constexpr int base = sizeof(T) * 10;
  static int limit() { return 3; }
  enum { two = 2 };
  struct Inner { T c[5]; };
};

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  Later<char> c;
  checks.fail_if("c-v", (c.v != 13) ? true : false);
  checks.fail_if("c-data", (c.data() != 10) ? true : false);
  checks.fail_if("c-call", (c.call() != 3) ? true : false);
  checks.fail_if("c-enumerator", (c.enumerator() != 2) ? true : false);
  checks.fail_if("c-size", (c.size() != 5) ? true : false);
  checks.fail_if("c-typed", (c.typed() != 12) ? true : false);
  Later<int> i;
  checks.fail_if("i-v", (i.v != 43) ? true : false);
  checks.fail_if("i-size", (i.size() != 20) ? true : false);
  checks.fail_if("i-typed", (i.typed() != 42 || i.typed(5) != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
