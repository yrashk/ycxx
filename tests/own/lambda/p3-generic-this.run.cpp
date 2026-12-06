// CHECKS: c-bump-all c-n-10 c-snapshot c-n-1000
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a generic lambda in a member function capturing `this` (explicitly, by `[=,
// this]` and by `[&]`) or `*this` reaches the object's members from each specialization
// ([expr.prim.lambda.capture], [expr.prim.lambda.closure], [expr.prim.this]).
struct Counter {
  int n = 0;
  int bumpAll() {
    auto add = [this](auto x) { n += x; return n; };
    add(1);
    add('\2');
    add(3L);
    auto twice = [=, this](auto x) { return n * 2 + x; };
    auto viaRef = [&](auto x) { n = n + static_cast<int>(x); };
    viaRef('\4');
    return twice(0L) + twice(1);
  }
  int snapshot() {
    auto snap = [*this](auto x) { return n + x; };
    n = 1000;
    return snap(0) + snap('\0');
  }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Counter c;
  checks.fail_if("c-bump-all", (c.bumpAll() != 41) ? true : false);
  checks.fail_if("c-n-10", (c.n != 10) ? true : false);
  checks.fail_if("c-snapshot", (c.snapshot() != 20) ? true : false);
  checks.fail_if("c-n-1000", (c.n != 1000) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
