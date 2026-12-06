// CHECKS: p-w-42 p-w-51 p-nested p-derived p-pair m-w peer-calls
#include "../coverage-checks.h"
// #2079: a member's or base's forwarding constructor template beats the copy that a class's
// implicit move constructor would fall back to ([over.match.best], [over.ics.rank]), so the move
// is not trivial ([class.copy.ctor]/11) and the class is not trivial for the purposes of calls
// (Itanium C++ ABI §3.1.2.3): it passes and returns by address, as with Clang. Each passes from
// ycxx to the peer, back from the peer to ycxx, and returns from the peer. Copies from lvalues
// still select the trivial copy constructor.
// XFAIL: gcc GCC 16 passes these classes in registers; -fcompat=gcc follows it (docs/compatibility.toml, trivially-copyable-template-selection)
// PEER: template-move-peer.cpp
// EXIT: 0
struct C { int v; C(int x) : v(x) {} C(const C&) = default; template <class T> C(T&& o) : v(o.v + 1000) {} };
struct W { C c; };
struct Nested { W w; long k; };
struct Derived : C { Derived(int x) : C(x) {} };
struct Pair { C c[2]; };
int p_w(W x, int z); int p_nested(Nested x); int p_derived(Derived x); int p_pair(Pair x);
W r_w(int v); Nested r_nested(int v); Pair r_pair(int v);
int peer_calls();
int m_w(W x, int z) { return x.c.v * 10 + z; }
int m_nested(Nested x) { return x.w.c.v * 100 + int(x.k); }
int m_derived(Derived x) { return x.v; }
int m_pair(Pair x) { return x.c[0].v * 10 + x.c[1].v; }
using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("p-w-42", (p_w(r_w(4), 2) != 42) ? true : false);
  W w{C(5)};
  checks.fail_if("p-w-51", (p_w(w, 1) != 51) ? true : false);
  checks.fail_if("p-nested", (p_nested(r_nested(6)) != 603) ? true : false);
  checks.fail_if("p-derived", (p_derived(Derived(7)) != 7) ? true : false);
  checks.fail_if("p-pair", (p_pair(r_pair(1)) != 12) ? true : false);
  checks.fail_if("m-w", (m_w(r_w(8), 1) != 81) ? true : false);
  const int final_status = peer_calls();
  checks.check("peer-calls", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
