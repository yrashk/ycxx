// CHECKS: a-v a-get-1 a-get-7 box-static-cast box-11 b-add-22-l b-add-23-l c-get
#include "../coverage-checks.h"
// ι (#300): member functions and a constructor of a class template with default arguments that
// depend on the template's parameters, instantiated per specialization
// ([dcl.fct.default]/1, [temp.inst], [class.default.ctor]/1).
// EXIT: 0
template<class T, int N = 4>
struct Box {
  T v;
  Box(T v = T(1)) : v(v) {}
  T get(T fallback = T(7)) const { return v ? v : fallback; }
  static int size(int extra = N) { return static_cast<int>(sizeof(T)) + extra; }
  T add(T d = T(N)) { v = v + d; return v; }
};

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Box<int> a;
  checks.fail_if("a-v", (a.v != 1) ? true : false);
  checks.fail_if("a-get-1", (a.get() != 1) ? true : false);
  a.v = 0;
  checks.fail_if("a-get-7", (a.get() != 7 || a.get(3) != 3) ? true : false);
  checks.fail_if("box-static-cast", (Box<int>::size() != static_cast<int>(sizeof(int)) + 4) ? true : false);
  checks.fail_if("box-11", (Box<char, 10>::size() != 11) ? true : false);
  Box<long, 20> b(2);
  checks.fail_if("b-add-22-l", (b.add() != 22L) ? true : false);
  checks.fail_if("b-add-23-l", (b.add(1) != 23L) ? true : false);
  Box<char> c;
  checks.fail_if("c-get", (c.get() != 1 || c.add() != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
