// CHECKS: by-name field peer
#include "../coverage-checks.h"
// #1884 [dcl.type.decltype], Itanium C++ ABI §5.1.5.8, §5.1.6
// A specialization's symbol encodes its template's trailing `decltype` as written: `DT cl 1h fp_ E E`
// for a dependent call, its callee unresolved, and `Dt dt fp_ 1x E` for a member access. The
// peer, compiled by the oracle, calls these specializations by name.
// PEER: symbols-peer.cpp
long h(const char* s) { return s[1] == 'b' ? 2 : 3; }
template <class A>
auto by_name(A a) -> decltype(h(a)) { return h(a); }

namespace n {
struct E { int v; };
inline long mk(E e) { return e.v; }
}  // namespace n
template <class T>
auto by_adl(T e) -> decltype(mk(e)) { return mk(e); }

struct S {
  short x;
  short m() const { return 3; }
};
template <class T>
auto field(const T& t) -> decltype(t.x) { return t.x; }
template <class T>
auto method(const T& t) -> decltype(t.m()) { return t.m(); }
template <class T>
auto deref(T p) -> decltype(*p) { return *p; }

long peer();

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("by-name", (by_name("ab") != 2 || by_adl(n::E{5}) != 5) ? true : false);
  S s{4};
  int i = 6;
  checks.fail_if("field", (field(s) != 4 || method(s) != 3 || deref(&i) != 6) ? true : false);
  const int final_status = peer() == 20 ? 0 : 3;
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
