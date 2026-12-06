// CHECKS: h-call h-call-this h-other i-call i-call-this describe
#include "../coverage-checks.h"
// ζ c2 (#88): inside a member function of a class template, an unqualified call whose argument
// has a dependent type is looked up twice: ordinary lookup at the template's definition, plus
// argument-dependent lookup at the point of instantiation. describe(const geo::Point&), declared
// after the template in the argument's namespace, is found by ADL; for an int member only the
// describe(long) visible at the definition is a candidate, although describe(int) is declared
// later; and a name not declared at all at the definition is fine when the call is dependent
// ([temp.res], [temp.dep.general], [temp.dep.candidate], [basic.lookup.argdep], [temp.point]).
// EXIT: 0
int describe(long) { return 1; }

template<class T>
struct Holder {
  T v;
  int call() const { return describe(v); }
  int call_this() const { return describe(this->v) * 2; }
  int other() const { return measure(v); }
};

namespace geo {
  struct Point {
    int x;
  };
  int describe(const Point& p) { return 10 + p.x; }
  int measure(const Point& p) { return 100 + p.x; }
}

int describe(int) { return 3; }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Holder<geo::Point> h{{2}};
  checks.fail_if("h-call", (h.call() != 12) ? true : false);
  checks.fail_if("h-call-this", (h.call_this() != 24) ? true : false);
  checks.fail_if("h-other", (h.other() != 102) ? true : false);
  Holder<int> i{5};
  checks.fail_if("i-call", (i.call() != 1) ? true : false);
  checks.fail_if("i-call-this", (i.call_this() != 2) ? true : false);
  checks.fail_if("describe", (describe(5) != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
