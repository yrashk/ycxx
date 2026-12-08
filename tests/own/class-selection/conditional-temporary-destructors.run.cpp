// CHECKS: r-value-1 r-value r-value-1-2 r-value-2 v-value-5 v-value-6 v-value-9 v-value-9-2
// CHECKS: v-value-23 v-value-14 f-value none i-value
#include "../coverage-checks.h"
// #740 [expr.log.and], [expr.log.or], [expr.cond], [class.temporary]/4: a temporary with a
// destructor created in a conditionally evaluated operand is destroyed at the end of the
// full-expression, last created first, only on the paths that created it.
// EXIT: 0
int events[16];
int count;

struct V {
  int id;
  explicit V(int k) noexcept : id(k) {}
  ~V() noexcept { events[count++] = id; }
  bool ok() const noexcept { return id > 0; }
  int get() const noexcept { return id; }
};

V make(int k) noexcept { return V(k); }

// Whether exactly `n` destructors ran, for `a`, `b` and `c` in order; then forgets them.
bool destroyed(int n, int a, int b = 0, int c = 0) {
  const int want[] = {a, b, c};
  bool same = count == n;
  for (int i = 0; same && i < n; ++i) same = events[i] == want[i];
  count = 0;
  return same;
}
bool none() {
  bool same = count == 0;
  count = 0;
  return same;
}

constexpr int constant_destructions(bool c) {
  int d = 0;
  struct W {
    int* d;
    constexpr ~W() { ++*d; }
    constexpr bool ok() const { return true; }
  };
  bool r = c && W{&d}.ok();
  r = !c || W{&d}.ok();
  int v = c ? (W{&d}.ok() ? 1 : 0) : (W{&d}.ok() ? 2 : 3);
  return r && v >= 0 ? d : -1;
}
static_assert(constant_destructions(true) == 3);
static_assert(constant_destructions(false) == 1);

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks, int argc, char**) {
  const bool t = argc == 1, f = !t;

  bool r = t && V(1).ok();
  checks.fail_if("r-value-1", (!r || !destroyed(1, 1)) ? true : false);
  r = f && V(2).ok();
  checks.fail_if("r-value", (r || !none()) ? true : false);

  r = f || V(3).ok();
  checks.fail_if("r-value-1-2", (!r || !destroyed(1, 3)) ? true : false);
  r = t || V(4).ok();
  checks.fail_if("r-value-2", (!r || !none()) ? true : false);

  int v = t ? V(5).get() : V(6).get();
  checks.fail_if("v-value-5", (v != 5 || !destroyed(1, 5)) ? true : false);
  v = f ? V(5).get() : V(6).get();
  checks.fail_if("v-value-6", (v != 6 || !destroyed(1, 6)) ? true : false);

  // Created before and after the conditional one: the destructors run in reverse.
  v = (V(7).get(), t && make(8).ok(), V(9).get());
  checks.fail_if("v-value-9", (v != 9 || !destroyed(3, 9, 8, 7)) ? true : false);
  v = (V(7).get(), f && make(8).ok(), V(9).get());
  checks.fail_if("v-value-9-2", (v != 9 || !destroyed(2, 9, 7)) ? true : false);

  // Nested, and two in the selected arm, whose order is unspecified ([expr.add]).
  v = t ? (f ? V(10).get() : V(11).get() + V(12).get()) : 0;
  const bool either = count == 2 && ((events[0] == 12 && events[1] == 11) || (events[0] == 11 && events[1] == 12));
  count = 0;
  checks.fail_if("v-value-23", (v != 23 || !either) ? true : false);
  v = t ? (t && V(13).ok() ? V(14).get() : 0) : V(15).get();
  checks.fail_if("v-value-14", (v != 14 || !destroyed(2, 14, 13)) ? true : false);

  // In a condition, and once per iteration of a loop.
  checks.fail_if("f-value", (f && !make(16).ok()) ? true : false);
  checks.fail_if("none", (!none()) ? true : false);
  int i = 1;
  while (i < 3 && V(i).ok()) ++i;
  checks.fail_if("i-value", (i != 3 || !destroyed(2, 1, 2)) ? true : false);
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
