// CHECKS: c-value c-add-4 c-add-14 c-add-limit counter-make-13 counter-make-17 c-make p-add
// CHECKS: r-add-limit
#include "../coverage-checks.h"
// ι (#300): default arguments of non-static and static member functions, naming a static data
// member and an enumerator of the class declared before the function; calls through an object,
// a pointer and the class name (a default added by an out-of-class definition is in
// member-default-out-of-class.run.cpp)
// ([dcl.fct.default]/1, /6, /9, [class.mfct], [class.static.mfct]).
// EXIT: 0
struct Counter {
  enum Step { one = 1, ten = 10 };
  static int start;
  static constexpr int limit = 50;
  int value;

  Counter() : value(start) {}
  int add(int n = one) { value += n; return value; }
  int add_limit(int n = limit) const { return value + n; }
  static int make(int k = ten, int base = start) { return k + base; }
};

int Counter::start = 3;

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  Counter c;
  checks.fail_if("c-value", (c.value != 3) ? true : false);
  checks.fail_if("c-add-4", (c.add() != 4) ? true : false);
  checks.fail_if("c-add-14", (c.add(Counter::ten) != 14) ? true : false);
  checks.fail_if("c-add-limit", (c.add_limit() != 64) ? true : false);
  checks.fail_if("counter-make-13", (Counter::make() != 13) ? true : false);
  Counter::start = 7;
  checks.fail_if("counter-make-17", (Counter::make() != 17) ? true : false);  // the static member is read at each call
  checks.fail_if("c-make", (c.make(1) != 8) ? true : false);
  Counter* p = &c;
  checks.fail_if("p-add", (p->add() != 15) ? true : false);
  const Counter& r = c;
  checks.fail_if("r-add-limit", (r.add_limit(1) != 16) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
