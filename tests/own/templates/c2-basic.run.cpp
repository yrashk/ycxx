// CHECKS: public-data-member initial-getter updated-getter character-specialization
// CHECKS: long-specialization bool-specialization
#include "../coverage-checks.h"
// ζ c2 (#88): a class template at namespace scope with one type parameter, a data member of the
// parameter's type and a member function defined in the class; Box<int> and Box<char> are
// specializations initialized as aggregates ([temp.class], [temp.names], [temp.inst],
// [dcl.init.aggr]).
// EXIT: 0
template<class T>
struct Box {
  T v;
  T get() const { return v; }
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Box<int> a{41};
  checks.fail_if("public-data-member", (a.v != 41) ? true : false);
  checks.fail_if("initial-getter", (a.get() != 41) ? true : false);
  a.v = 7;
  checks.fail_if("updated-getter", (a.get() != 7) ? true : false);
  Box<char> c{'x'};
  checks.fail_if("character-specialization", (c.get() != 'x') ? true : false);
  Box<long> l{-5L};
  checks.fail_if("long-specialization", (l.get() != -5L) ? true : false);
  Box<bool> b{true};
  checks.fail_if("bool-specialization", (!b.get()) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
