// CHECKS: e-n count
#include "../coverage-checks.h"
// #740 [except.ctor]/2, [class.temporary]/4: an exception from a later operand destroys the
// temporaries that conditionally evaluated operands created, and only those.
// EXIT: 0
// XFAIL: ycxx@darwin-arm64 Class exception handlers require Darwin lowering (#1930) and Mach-O handler LSDA linking (#72)
int events[8];
int count;

struct V {
  int id;
  explicit V(int k) noexcept : id(k) {}
  ~V() noexcept { events[count++] = id; }
  bool ok() const noexcept { return id > 0; }
};

struct E {
  int n;
};

int thrower(bool really) {
  if (really) throw E{7};
  return 1;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks, int argc, char**) {
  const bool t = argc == 1, f = !t;
  try {
    bool r = (t && V(1).ok()) && (f || V(2).ok()) && thrower(t) > 0;
    return r ? 1 : 2;
  } catch (const E& e) {
    checks.fail_if("e-n", (e.n != 7 || count != 2 || events[0] != 2 || events[1] != 1) ? true : false);
  }
  count = 0;
  try {
    int v = (f ? V(3).ok() : V(4).ok()) ? thrower(t) : 0;
    return v;
  } catch (const E&) {
    checks.fail_if("count", (count != 1 || events[0] != 4) ? true : false);
  }
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
