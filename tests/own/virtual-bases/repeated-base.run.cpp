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

int main() {
  {
    D d;
    if (d.va() != 1 || d.b != 2 || d.d != 4) return 1;
    D copy(d);
    if (copy.va() != 11) return 2;
    D other;
    other = d;
    if (other.va() != 21) return 3;
  }
  // The virtual `A` (1) before the direct one (2); destroyed in the reverse order.
  const int own[] = {1, 2, 51, 52, 3, 4, 72, 71, 122, 121, 112, 111, 102, 101};
  if (int failed = check(10, own)) return failed;
  {
    F f;
    if (f.va() != 5 || f.c != 6 || f.b != 2 || f.f != 7) return 20;
    F g(f);
    if (g.va() != 15) return 21;
  }
  const int through_c[] = {5, 6, 55, 56, 116, 115, 106, 105};
  if (int failed = check(30, through_c)) return failed;
  // The peer's `E` constructs the virtual `A`, then `D`'s base-object constructor the direct one.
  if (peer_make() != 75) return 40;
  const int derived[] = {7, 8, 1007, 2005, 108, 107};
  if (int failed = check(50, derived)) return failed;
  {
    D d;
    D other;
    if (peer_copy(d) != 19 || peer_assign(other, d) != 29) return 60;
  }
  const int peer_copies[] = {9, 10, 11, 12, 59, 60, 120, 119, 80, 79, 130, 129, 110, 109};
  if (int failed = check(70, peer_copies)) return failed;
  return 0;
}
