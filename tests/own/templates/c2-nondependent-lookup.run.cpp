// CHECKS: fixed-name dependent-name namespace-helper
#include "../coverage-checks.h"
// ζ c2 (#88): inside a member function of a class template, a call whose arguments are not
// dependent is bound where the template is defined: helper(1) uses helper(long), the only
// declaration then visible, although helper(int), a better match, is declared before the
// instantiation. A dependent call with an int argument also sees only helper(long): ordinary
// lookup happens at the definition, and argument-dependent lookup adds nothing for a fundamental
// type ([temp.res], [temp.nondep], [temp.dep.candidate], [basic.lookup.argdep]).
// EXIT: 0
int helper(long) { return 1; }

template<class T>
struct Box {
  T v;
  int fixed() const { return helper(1); }
  int dependent() const { return helper(v); }
};

int helper(int) { return 2; }

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Box<int> b{0};
  checks.fail_if("fixed-name", (b.fixed() != 1) ? true : false);
  checks.fail_if("dependent-name", (b.dependent() != 1) ? true : false);
  checks.fail_if("namespace-helper", (helper(1) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
