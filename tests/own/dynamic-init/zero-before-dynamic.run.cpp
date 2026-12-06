// CHECKS: seen seen-pointer effects-seen later pointer later-value effects
#include "../coverage-checks.h"
// ι (#94), spec-only: zero-initialization of every static-storage variable happens before any
// dynamic initialization ([basic.start.static]), so an initializer that reads a variable defined
// later, whose own dynamic initialization has not happened yet, sees zero; that variable is
// initialized afterwards, in its turn ([basic.start.dynamic]). The later initializers change
// another static object (`effects`), so the implementation may not initialize them early instead
// ([basic.start.static]/3), which would make the value read unspecified.
// EXIT: 0
int effects;

int f() {
  ++effects;
  return 7;
}

int* note(int* p) {
  ++effects;
  return p;
}

int later_value();
int* later_pointer();

int seen = later_value() + 1;
int* seen_pointer = later_pointer();
int effects_seen = effects;

int later = f();
int* pointer = note(&later);

int later_value() { return later; }
int* later_pointer() { return pointer; }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("seen", (seen != 1) ? true : false);
  checks.fail_if("seen-pointer", (seen_pointer != 0) ? true : false);
  checks.fail_if("effects-seen", (effects_seen != 0) ? true : false);
  checks.fail_if("later", (later != 7) ? true : false);
  checks.fail_if("pointer", (pointer != &later) ? true : false);
  checks.fail_if("later-value", (later_value() != 7) ? true : false);
  checks.fail_if("effects", (effects != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
