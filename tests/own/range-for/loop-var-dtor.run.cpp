// CHECKS: made-i destroyed sum made-4 made-base-made made-base-made-2 made-base-made-3
// CHECKS: made-destroyed made-3
#include "../coverage-checks.h"
// ι (#298): a loop variable of class type with a destructor is declared inside the loop body
// of the equivalent while loop, so it is constructed from `*__begin` and destroyed once per
// iteration, at the end of each iteration, including one left by continue or break
// ([stmt.ranged]/1, [stmt.while], [stmt.jump]/2).
// EXIT: 0
int made = 0;
int destroyed = 0;

struct Tracker {
  int v;
  Tracker(int x) : v(x) { ++made; }
  Tracker(const Tracker& o) : v(o.v) { ++made; }
  ~Tracker() { ++destroyed; }
};

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  int a[4] = {1, 2, 3, 4};
  int i = 0;
  int sum = 0;
  for (Tracker t : a) {
    // Each earlier iteration's variable is already gone; this one is alive.
    checks.fail_if("made-i", (made != i + 1) ? true : false);
    checks.fail_if("destroyed", (destroyed != i) ? true : false);
    sum += t.v;
    ++i;
  }
  checks.fail_if("sum", (sum != 10) ? true : false);
  checks.fail_if("made-4", (made != 4 || destroyed != 4) ? true : false);

  // Copies of class elements: one copy constructed and destroyed per element; the elements
  // themselves are destroyed only when the array goes out of scope.
  made = 0;
  destroyed = 0;
  {
    Tracker ts[3] = {Tracker(5), Tracker(6), Tracker(7)};
    int base_made = made;
    int base_destroyed = destroyed;
    i = 0;
    for (Tracker t : ts) {
      checks.fail_if("made-base-made", (made != base_made + i + 1 || destroyed != base_destroyed + i) ? true : false);
      ++i;
    }
    checks.fail_if("made-base-made-2", (made != base_made + 3 || destroyed != base_destroyed + 3) ? true : false);

    // By reference: nothing constructed or destroyed.
    for (const Tracker& t : ts) sum += t.v;
    checks.fail_if("made-base-made-3", (made != base_made + 3 || destroyed != base_destroyed + 3) ? true : false);
  }
  checks.fail_if("made-destroyed", (made != destroyed) ? true : false);

  // continue and break still destroy the iteration's variable.
  made = 0;
  destroyed = 0;
  for (Tracker t : a) {
    if (t.v == 2) continue;
    if (t.v == 3) break;
  }
  checks.fail_if("made-3", (made != 3 || destroyed != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
