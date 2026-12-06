// CHECKS: c-get-3 c-get-7 c-self c-count c-get-108 l-get
#include "../coverage-checks.h"
// ζ c2 (#88): member functions defined in a class template use this, explicitly and
// implicitly, read and write data members of dependent type, call other member functions, and
// may use a member declared later in the class ([temp.class], [class.mfct.non.static],
// [expr.prim.this], [class.mem]).
// EXIT: 0
template<class T>
struct Counter {
  T count;
  void add(T n) { this->count += n; }
  void twice(T n) { add(n); this->add(n); }
  T get() const { return count + extra; }
  Counter* self() { return this; }
  T extra;
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Counter<int> c{0, 0};
  c.add(3);
  checks.fail_if("c-get-3", (c.get() != 3) ? true : false);
  c.twice(2);
  checks.fail_if("c-get-7", (c.get() != 7) ? true : false);
  checks.fail_if("c-self", (c.self() != &c) ? true : false);
  c.self()->add(1);
  checks.fail_if("c-count", (c.count != 8) ? true : false);
  c.extra = 100;
  checks.fail_if("c-get-108", (c.get() != 108) ? true : false);
  Counter<long> l{10L, 0L};
  l.twice(-5L);
  checks.fail_if("l-get", (l.get() != 0L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
