// CHECKS: explicit-bool-true explicit-bool-false implicit-int-context
#include "../coverage-checks.h"
// [over.match.conv]/1.1, [over.match.best.general]/2.2, [over.ics.rank]/3.2.2: in a contextual
// conversion the explicit conversion to bool (an identity) beats the implicit conversion to int
// (a boolean conversion); copy-initialization of an int sees only the implicit one.
struct Both {
  int v;
  explicit operator bool() const { return v == 1; }
  operator int() const { return v + 40; }
};

using Coverage = ycxx_test::Checks<3>;

int exercise(Coverage& checks, int argc, char** argv) {
  Both b{argc};
  if (checks.fail_if("explicit-bool-true", !b))
    return 1;      // operator bool: true; operator int would give 41, also true
  Both z{argc + 1};
  if (checks.fail_if("explicit-bool-false", static_cast<bool>(z)))
    return 2;       // operator bool: false; operator int would give 42, true
  int i = b;             // operator int
  const int final_status = i == argc + 40 ? 0 : 3;
  checks.check("implicit-int-context", final_status == 0);
  return final_status;
}

int main(int argc, char** argv) {
  Coverage checks;
  const int status = exercise(checks, argc, argv);
  checks.report();
  return status;
}
