// CHECKS: x-value-10 r-value x-value-2 total copies-0 b-data-2 b-data-0 copies-1 y-value b-at
// CHECKS: which-1 which-2 which-2-2 tmp
#include "../coverage-checks.h"
// δ s3 (#86): lvalue references: aliases of locals and members, reference parameters that
// modify the argument, `const S&` parameters that copy nothing, functions returning a
// reference that can be assigned through, and overloading on `T&` versus `const T&`
// ([dcl.ref], [dcl.init.ref], [expr.call], [over.ics.rank]).
// EXIT: 0
int copies = 0;

struct Big {
  int data[4];
  Big() : data{1, 2, 3, 4} {}
  Big(const Big& o) : data{o.data[0], o.data[1], o.data[2], o.data[3]} { ++copies; }
  int& at(int i) { return data[i]; }
  int sum() const { return data[0] + data[1] + data[2] + data[3]; }
};

void swap_ints(int& a, int& b) {
  int t = a;
  a = b;
  b = t;
}

int total(const Big& b) { return b.sum(); }

int& larger(int& a, int& b) { return a > b ? a : b; }

int which(int&) { return 1; }
int which(const int&) { return 2; }

using Coverage = ycxx_test::Checks<14>;

static int exercise(Coverage& checks) {
  int x = 1, y = 2;
  int& r = x;
  r = 10;
  checks.fail_if("x-value-10", (x != 10) ? true : false);
  checks.fail_if("r-value", (&r != &x) ? true : false);
  swap_ints(x, y);
  checks.fail_if("x-value-2", (x != 2 || y != 10) ? true : false);

  Big b;
  checks.fail_if("total", (total(b) != 10) ? true : false);
  checks.fail_if("copies-0", (copies != 0) ? true : false);  // bound directly, no copy
  b.at(2) = 30;
  checks.fail_if("b-data-2", (b.data[2] != 30 || total(b) != 37) ? true : false);
  Big& br = b;
  br.at(0) = 0;
  checks.fail_if("b-data-0", (b.data[0] != 0) ? true : false);
  Big c = br;
  checks.fail_if("copies-1", (copies != 1 || c.sum() != 36) ? true : false);

  larger(x, y) = 0;
  checks.fail_if("y-value", (y != 0 || x != 2) ? true : false);
  int& m = b.data[3];
  m += 1;
  checks.fail_if("b-at", (b.at(3) != 5) ? true : false);

  const int k = 5;
  checks.fail_if("which-1", (which(x) != 1) ? true : false);
  checks.fail_if("which-2", (which(k) != 2) ? true : false);
  checks.fail_if("which-2-2", (which(7) != 2) ? true : false);  // a temporary binds only to const int&
  const int& tmp = x + 100;
  checks.fail_if("tmp", (tmp != 102) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
