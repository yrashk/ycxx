// CHECKS: a-get b-get
#include "../coverage-checks.h"
// A complete-class context of a nested class is also one of its enclosing class
// ([class.mem.general]): a nested class's default argument names a member the enclosing class
// declares later, in an ordinary class and in a class template ([dcl.fct.default]).
// EXIT: 0
struct Outer {
  struct Nested { int get(int x = later + 1) { return x; } };
  static constexpr int later = 100;
};

template<class T>
struct OuterT {
  struct Nested { int get(int x = later + int(sizeof(T))) { return x; } };
  static constexpr int later = 200;
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Outer::Nested a;
  checks.fail_if("a-get", (a.get() != 101 || a.get(3) != 3) ? true : false);
  OuterT<int>::Nested b;
  checks.fail_if("b-get", (b.get() != 204) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
