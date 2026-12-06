// CHECKS: use-1 use-1-2 use-other pick
#include "../coverage-checks.h"
// ζ f1 (#88): a non-dependent name in a template body is looked up and bound where the template
// is defined: a better overload declared after the template is not considered when it is
// instantiated, while a call outside the template sees it ([temp.res], [temp.nondep]).
// EXIT: 0
int pick(long) { return 1; }

template<class T>
int use(T) { return pick(5); }

template<class T>
int use_other(T x) { return pick(5) * 10 + x; }

int pick(int) { return 2; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("use-1", (use(0) != 1) ? true : false);
  checks.fail_if("use-1-2", (use('c') != 1) ? true : false);
  checks.fail_if("use-other", (use_other(3) != 13) ? true : false);
  checks.fail_if("pick", (pick(5) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
