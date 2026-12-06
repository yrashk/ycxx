// CHECKS: r-size r-contains r-overlaps m-size m-hi total cp-size
#include "../coverage-checks.h"
// δ s2 (#86): const member functions called on const and non-const objects and through
// pointers to const; a non-const member function that calls a const one
// ([class.mfct.non.static], [class.this], [dcl.type.cv]).
// EXIT: 0
struct Range {
  int lo;
  int hi;

  int size() const { return hi - lo; }
  bool contains(int v) const { return v >= lo && v < hi; }
  bool overlaps(const Range* o) const { return contains(o->lo) || o->contains(lo); }
  void grow(int n) {
    if (size() + n >= 0) hi += n;
  }
};

int total(const Range* rs, int n) {
  int t = 0;
  for (int i = 0; i < n; i++) t += rs[i].size();
  return t;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  const Range r = {2, 7};
  checks.fail_if("r-size", (r.size() != 5) ? true : false);
  checks.fail_if("r-contains", (!r.contains(6) || r.contains(7)) ? true : false);
  Range m = {6, 9};
  checks.fail_if("r-overlaps", (!r.overlaps(&m) || !m.overlaps(&r)) ? true : false);
  m.grow(-4);
  checks.fail_if("m-size", (m.size() != 3) ? true : false);
  m.grow(2);
  checks.fail_if("m-hi", (m.hi != 11) ? true : false);
  Range rs[3] = {{0, 1}, {0, 2}, {5, 10}};
  checks.fail_if("total", (total(rs, 3) != 8) ? true : false);
  const Range* cp = &m;
  checks.fail_if("cp-size", (cp->size() != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
