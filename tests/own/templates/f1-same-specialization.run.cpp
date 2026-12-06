// CHECKS: add-3 add-7 add-11 add3 calls-5 add-3-2 add-3-l calls-7 offset-5 offset-6 offset-7
#include "../coverage-checks.h"
// ζ f1 (#88): the same specialization named several times: by deduction from int lvalues,
// rvalues and const ints, by an explicit argument, from main and from another template, and
// for a non-type parameter by two constant expressions with the same value. Every use calls one
// function, which counts its calls through a reference ([temp.inst], [temp.type],
// [temp.deduct.call]).
// EXIT: 0
int calls = 0;

template<class T>
T add(T a, T b, int& counter) {
  counter = counter + 1;
  return a + b;
}

template<class T>
T add3(T a, T b, T c, int& counter) { return add(add(a, b, counter), c, counter); }

template<int N>
int offset(int x) { return x + N; }

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  int i = 1;
  const int ci = 2;
  checks.fail_if("add-3", (add(i, ci, calls) != 3) ? true : false);
  checks.fail_if("add-7", (add(3, 4, calls) != 7) ? true : false);
  checks.fail_if("add-11", (add<int>(5, 6, calls) != 11) ? true : false);
  checks.fail_if("add3", (add3(1, 2, 3, calls) != 6) ? true : false);
  checks.fail_if("calls-5", (calls != 5) ? true : false);
  checks.fail_if("add-3-2", (add('\1', '\2', calls) != 3) ? true : false);
  checks.fail_if("add-3-l", (add(1L, 2L, calls) != 3L) ? true : false);
  checks.fail_if("calls-7", (calls != 7) ? true : false);
  checks.fail_if("offset-5", (offset<4>(1) != 5) ? true : false);
  checks.fail_if("offset-6", (offset<2 + 2>(2) != 6) ? true : false);
  checks.fail_if("offset-7", (offset<4>(3) != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
