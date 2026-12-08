// CHECKS: d-va copy-va other-va f-va g-va peer-make peer-copy
#include "../coverage-checks.h"
// #2511 [class.mi]/4, /6: a class can have a direct nonvirtual base that is also one of its
// virtual bases. Each `A` is its own subobject: the most derived class constructs the virtual one
// first ([class.base.init]/13) and destroys it last ([class.dtor]/13); a base-object constructor
// or destructor leaves it alone but keeps the direct one. The implicit copy and assignment copy
// each, the virtual one through `B` ([class.copy.ctor]/14, [class.copy.assign]/12). The peer's
// `E` derives from `D` and uses its base-object variants; its copy and assignment of `D` are
// its compiler's (Itanium C++ ABI §2.4, §2.6).
// PEER: repeated-base-peer.cpp
// EXIT: 0
#include "repeated-base-peer.h"
int trace[64];
int n;
int made;
void log(int v) { trace[n++] = v; }
A::A(int v) : a(v ? v : ++made) { log(a); }
A::A(const A& o) : a(o.a + 10) { log(50 + o.a); }
A& A::operator=(const A& o) {
  a = o.a + 20;
  log(70 + o.a);
  return *this;
}
A::~A() { log(100 + a); }
B::B() : A(3) {}
int B::va() { return a; }
D::D() : B() {}

// 0 if the trace is `expected`, else `code`; the trace restarts.
template <int N>
int check(int code, const int (&expected)[N]) {
  const bool same = n == N && [&] {
    for (int i = 0; i < N; ++i)
      if (trace[i] != expected[i]) return false;
    return true;
  }();
  n = 0;
  return same ? 0 : code;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  {
    D d;
    checks.fail_if("d-va", (d.va() != 1 || d.b != 2 || d.d != 4) ? true : false);
    D copy(d);
    checks.fail_if("copy-va", (copy.va() != 11) ? true : false);
    D other;
    other = d;
    checks.fail_if("other-va", (other.va() != 21) ? true : false);
  }
  // The virtual `A` (1) before the direct one (2); destroyed in the reverse order.
  const int own[] = {1, 2, 51, 52, 3, 4, 72, 71, 122, 121, 112, 111, 102, 101};
  if (int failed = check(10, own)) return failed;
  {
    F f;
    checks.fail_if("f-va", (f.va() != 5 || f.c != 6 || f.b != 2 || f.f != 7) ? true : false);
    F g(f);
    checks.fail_if("g-va", (g.va() != 15) ? true : false);
  }
  const int through_c[] = {5, 6, 55, 56, 116, 115, 106, 105};
  if (int failed = check(30, through_c)) return failed;
  // The peer's `E` constructs the virtual `A`, then `D`'s base-object constructor the direct one.
  checks.fail_if("peer-make", (peer_make() != 75) ? true : false);
  const int derived[] = {7, 8, 1007, 2005, 108, 107};
  if (int failed = check(50, derived)) return failed;
  {
    D d;
    D other;
    checks.fail_if("peer-copy", (peer_copy(d) != 19 || peer_assign(other, d) != 29) ? true : false);
  }
  const int peer_copies[] = {9, 10, 11, 12, 59, 60, 120, 119, 80, 79, 130, 129, 110, 109};
  if (int failed = check(70, peer_copies)) return failed;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
