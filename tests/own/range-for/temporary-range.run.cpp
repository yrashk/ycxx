// CHECKS: temporary-live-in-body temporary-traversal end-of-loop-destruction
// CHECKS: reference-valid-in-body second-range-destruction destruction-after-break
#include "../coverage-checks.h"
// ι (#298): a range expression that is a prvalue of class type: the temporary is bound to
// `auto&& __range` and so lives until the loop ends ([stmt.ranged]/1, [class.temporary]/6); it
// is destroyed exactly once, after the last iteration and before the statement after the loop.
// Also when the loop is left by break.
// EXIT: 0
int alive = 0;
int destroyed = 0;

struct Range {
  int v[3];
  Range(int base) {
    v[0] = base;
    v[1] = base + 1;
    v[2] = base + 2;
    ++alive;
  }
  ~Range() {
    --alive;
    ++destroyed;
  }
  int* begin() { return v; }
  int* end() { return v + 3; }
};

Range make(int base) { return Range(base); }

using Coverage = ycxx_test::Checks<6>;

int exercise(Coverage& checks) {
  int sum = 0;
  int iterations = 0;
  for (int x : make(10)) {
    if (checks.fail_if("temporary-live-in-body", alive != 1 || destroyed != 0))
      return 1;
    sum += x;
    ++iterations;
  }
  if (checks.fail_if("temporary-traversal", iterations != 3 || sum != 33))
    return 2;
  if (checks.fail_if("end-of-loop-destruction", alive != 0 || destroyed != 1))
    return 3;

  // Elements of the temporary read by reference stay valid in the body.
  sum = 0;
  for (const int& x : make(1)) {
    if (checks.fail_if("reference-valid-in-body", destroyed != 1))
      return 4;
    sum += x;
  }
  if (checks.fail_if("second-range-destruction", sum != 6 || destroyed != 2))
    return 5;

  for (int x : make(5)) {
    if (x == 6) break;
  }
  if (checks.fail_if("destruction-after-break", alive != 0 || destroyed != 3))
    return 6;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
