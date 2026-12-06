// CHECKS: size-of-1 made-1 size-of-static-cast made-2 by-value-static-cast made-3 by-value-40
// CHECKS: made-4
#include "../coverage-checks.h"
// #356: a namespace-scope function template whose default argument depends on its template
// parameter and has class type: a class template specialization A<T>() and a class passed by
// value. Each use of the default constructs its object anew; a prvalue default initializes the
// parameter directly ([dcl.fct.default], [temp.inst], [dcl.init.general], [expr.call]).
// EXIT: 0
int made = 0, gone = 0;

template<class T>
struct A {
  int v;
  A() : v(static_cast<int>(sizeof(T))) { ++made; }
  A(const A& o) : v(o.v) { ++made; }
  ~A() { ++gone; }
};

template<class T>
int size_of(A<T> a = A<T>()) { return a.v; }

struct R {
  int v;
  R(int x) : v(x) { ++made; }
  R(const R& o) : v(o.v) { ++made; }
  ~R() { ++gone; }
};

template<class T>
int by_value(R r = R(sizeof(T) + 1)) { return r.v; }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("size-of-1", (size_of<char>() != 1) ? true : false);
  checks.fail_if("made-1", (made != 1 || gone != 1) ? true : false);
  checks.fail_if("size-of-static-cast", (size_of<int>() != static_cast<int>(sizeof(int))) ? true : false);
  checks.fail_if("made-2", (made != 2 || gone != 2) ? true : false);
  checks.fail_if("by-value-static-cast", (by_value<short>() != static_cast<int>(sizeof(short)) + 1) ? true : false);
  checks.fail_if("made-3", (made != 3 || gone != 3) ? true : false);
  checks.fail_if("by-value-40", (by_value<char>(R(40)) != 40) ? true : false);
  checks.fail_if("made-4", (made != 4 || gone != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
