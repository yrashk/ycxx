// CHECKS: n-value-2 n-value-1 n-value-2-2 n-value-4 pick s-take
#include "../coverage-checks.h"
// δ s3 (#86), from the step's review: the implicit copy constructor copies array members element
// by element ([class.copy.ctor]/14); a temporary bound to a braced reference, or through one of
// its members, lives as long as the reference ([class.temporary]/6); an rvalue reference to an
// rvalue is the better binding ([over.ics.rank]/3.2.3); an object pointer converts to `void*`
// ([conv.ptr]).
// EXIT: 0
int log_[16];
int n = 0;
struct E {
  int v;
  E(int x) : v(x) {}
  E(const E& o) : v(o.v + 1) { log_[n++] = 7; }
};
struct H { E arr[2]; };
struct A {
  int x;
  A(int v) : x(v) { log_[n++] = v; }
  ~A() { log_[n++] = -x; }
};
int pick(int&&) { return 1; }
int pick(const int&) { return 2; }
struct S {
  int seen;
  int take(void* p) { return p != nullptr ? 1 : 0; }
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  H h{{E(1), E(2)}};
  H h2 = h;
  checks.fail_if("n-value-2", (n != 2 || h2.arr[0].v != 2 || h2.arr[1].v != 3) ? true : false);
  n = 0;
  {
    const A& r{A(1)};
    checks.fail_if("n-value-1", (n != 1 || r.x != 1) ? true : false);
    const int& m = A(2).x;
    checks.fail_if("n-value-2-2", (n != 2 || m != 2 || r.x + m != 3) ? true : false);
  }
  checks.fail_if("n-value-4", (n != 4 || log_[2] != -2 || log_[3] != -1) ? true : false);
  int i = 0;
  checks.fail_if("pick", (pick(1) != 1 || pick(i) != 2) ? true : false);
  S s{0};
  checks.fail_if("s-take", (s.take(&i) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
