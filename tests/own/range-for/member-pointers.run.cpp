// CHECKS: sum-6 b-nonconst-calls-1 b-a-0 sum-36 b-nonconst-calls-2 sum-15 c-calls
#include "../coverage-checks.h"
// ι (#298): range-based for over a class whose member begin() and end() return pointers; a
// const object uses the const overloads, a non-const one the non-const overloads, chosen by the
// object expression of `__range.begin()`; begin and end are each called once, not once per
// iteration ([stmt.ranged]/1, [over.match.funcs]).
// EXIT: 0
struct Buf {
  int a[4];
  int n;
  int nonconst_calls;
  Buf() : n(3), nonconst_calls(0) {
    a[0] = 1;
    a[1] = 2;
    a[2] = 3;
    a[3] = 99;
  }
  int* begin() { ++nonconst_calls; return a; }
  int* end() { return a + n; }
  const int* begin() const { return a; }
  const int* end() const { return a + n; }
};

struct Counted {
  int a[2];
  mutable int calls;
  Counted() : calls(0) {
    a[0] = 7;
    a[1] = 8;
  }
  const int* begin() const { ++calls; return a; }
  const int* end() const { ++calls; return a + 2; }
};

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Buf b;
  int sum = 0;
  for (int x : b) sum += x;
  checks.fail_if("sum-6", (sum != 6) ? true : false);
  checks.fail_if("b-nonconst-calls-1", (b.nonconst_calls != 1) ? true : false);

  for (int& x : b) x += 10;
  checks.fail_if("b-a-0", (b.a[0] != 11 || b.a[2] != 13 || b.a[3] != 99) ? true : false);

  const Buf& cb = b;
  sum = 0;
  for (const int& x : cb) sum += x;
  checks.fail_if("sum-36", (sum != 36) ? true : false);
  checks.fail_if("b-nonconst-calls-2", (b.nonconst_calls != 2) ? true : false);

  const Counted c;
  sum = 0;
  for (auto x : c) sum += x;
  checks.fail_if("sum-15", (sum != 15) ? true : false);
  checks.fail_if("c-calls", (c.calls != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
