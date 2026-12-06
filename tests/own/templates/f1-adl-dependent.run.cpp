// CHECKS: call-12 call-twice call-1 call-1-2 describe
#include "../coverage-checks.h"
// ζ f1 (#88): an unqualified call with a dependent argument: the candidates are those found by
// ordinary lookup at the template's definition, plus those found by argument-dependent lookup
// at the point of instantiation. A function declared after the template is found for a class
// argument (its associated namespace is the global one); for an int argument only the earlier
// declaration is a candidate, even though a better one is declared later ([temp.res],
// [temp.dep.candidate], [basic.lookup.argdep], [temp.point]).
// EXIT: 0
int describe(long) { return 1; }

template<class T>
int call(const T& t) { return describe(t); }

template<class T>
int call_twice(const T& t) { return describe(t) + describe(t); }

struct Widget {
  int v;
};

int describe(const Widget& w) { return 10 + w.v; }
int describe(int) { return 3; }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Widget w{2};
  checks.fail_if("call-12", (call(w) != 12) ? true : false);
  checks.fail_if("call-twice", (call_twice(w) != 24) ? true : false);
  checks.fail_if("call-1", (call(5) != 1) ? true : false);
  checks.fail_if("call-1-2", (call('c') != 1) ? true : false);
  checks.fail_if("describe", (describe(5) != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
