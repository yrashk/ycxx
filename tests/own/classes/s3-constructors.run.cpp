// CHECKS: zero-num three-num half-num third-num q-num r-num e-num seven-num i-lo j-len k-len
#include "../coverage-checks.h"
// δ s3 (#86): constructors with parameters, a default constructor, mem-initializer lists,
// default member initializers combined with constructors, and the forms `S s(1, 2)`,
// `S s{1, 2}`, `S s = S(1, 2)`, `S s = {1, 2}` calling a constructor
// ([class.ctor], [class.base.init], [dcl.init.general], [dcl.init.list]).
// EXIT: 0
class Fraction {
  int num_;
  int den_ = 1;
  bool reduced_ = false;

public:
  Fraction() : num_(0) {}
  Fraction(int n) : num_(n) {}
  Fraction(int n, int d) : num_(n), den_(d), reduced_(true) {
    int a = n < 0 ? -n : n, b = d;
    while (b != 0) { int t = a % b; a = b; b = t; }
    if (a > 1) { num_ /= a; den_ /= a; }
  }
  int num() const { return num_; }
  int den() const { return den_; }
  bool reduced() const { return reduced_; }
};

struct Interval {
  int lo, hi;
  Interval(int a, int b) : lo(a < b ? a : b), hi(a < b ? b : a) {}
  int len() const { return hi - lo; }
};

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  Fraction zero;
  checks.fail_if("zero-num", (zero.num() != 0 || zero.den() != 1 || zero.reduced()) ? true : false);
  Fraction three(3);
  checks.fail_if("three-num", (three.num() != 3 || three.den() != 1) ? true : false);
  Fraction half(6, 12);
  checks.fail_if("half-num", (half.num() != 1 || half.den() != 2 || !half.reduced()) ? true : false);
  Fraction third{4, 12};
  checks.fail_if("third-num", (third.num() != 1 || third.den() != 3) ? true : false);
  Fraction q = Fraction(10, 4);
  checks.fail_if("q-num", (q.num() != 5 || q.den() != 2) ? true : false);
  Fraction r = {9, 6};
  checks.fail_if("r-num", (r.num() != 3 || r.den() != 2) ? true : false);
  Fraction e{};
  checks.fail_if("e-num", (e.num() != 0 || e.den() != 1) ? true : false);
  Fraction seven = 7;  // a converting constructor
  checks.fail_if("seven-num", (seven.num() != 7) ? true : false);

  Interval i(9, 2);
  checks.fail_if("i-lo", (i.lo != 2 || i.hi != 9 || i.len() != 7) ? true : false);
  Interval j = Interval(1, 4);
  checks.fail_if("j-len", (j.len() != 3) ? true : false);
  Interval k{5, 5};
  checks.fail_if("k-len", (k.len() != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
