// CHECKS: array-traversal by-value-independence reference-mutation const-reference-traversal
// CHECKS: forwarding-reference-traversal forwarding-reference-mutation element-identity
// CHECKS: element-count single-element const-array
#include "../coverage-checks.h"
// ι (#298): range-based for over an array with each kind of loop variable: by value (a copy, so
// changing it leaves the element alone), `int&` writing through to the elements, `const auto&`,
// `auto` and `auto&&` ([stmt.ranged]/1, the array case of the begin-expr in [stmt.ranged]/1.1,
// [dcl.type.auto.deduct]).
// EXIT: 0
using Coverage = ycxx_test::Checks<10>;

int exercise(Coverage& checks) {
  int a[4] = {1, 2, 3, 4};

  int sum = 0;
  for (int x : a) {
    sum += x;
    x = 100;
  }
  if (checks.fail_if("array-traversal", sum != 10))
    return 1;
  if (checks.fail_if("by-value-independence", a[0] != 1 || a[3] != 4))
    return 2;

  for (int& x : a) x *= 2;
  if (checks.fail_if("reference-mutation", a[0] != 2 || a[1] != 4 || a[2] != 6 || a[3] != 8))
    return 3;

  sum = 0;
  for (const auto& x : a) sum += x;
  if (checks.fail_if("const-reference-traversal", sum != 20))
    return 4;

  sum = 0;
  for (auto x : a) sum += x;
  if (checks.fail_if("forwarding-reference-traversal", sum != 20))
    return 5;

  for (auto&& x : a) x += 1;
  if (checks.fail_if("forwarding-reference-mutation", a[0] != 3 || a[3] != 9))
    return 6;

  // The reference binds to the element itself: its address is the element's.
  int i = 0;
  for (const int& x : a) {
    if (checks.fail_if("element-identity", &x != &a[i]))
      return 7;
    ++i;
  }
  if (checks.fail_if("element-count", i != 4))
    return 8;

  // A one-element array, and a const array.
  int one[1] = {42};
  int n = 0;
  for (int x : one) n += x;
  if (checks.fail_if("single-element", n != 42))
    return 9;
  const int c[3] = {5, 6, 7};
  n = 0;
  for (auto& x : c) n += x;
  if (checks.fail_if("const-array", n != 18))
    return 10;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
