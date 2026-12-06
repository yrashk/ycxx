// CHECKS: expect-51 peer-calls a-f expect-1437 expect-1437-2 expect-705307211 expect-2306
#include "../coverage-checks.h"
// #1780 Itanium C++ ABI §2.5.3, §2.6, §3.2.3: a class whose virtual bases are polymorphic, one
// of them with a non-primary dynamic base, interoperates with the peer's classes. The peer calls
// through this unit's tables and virtual thunks (`Tv0_n<v>_`, `Tvn<k>_n<v>_`); the peer's `Z`
// derives from this unit's `W` and constructs it through its base-object constructor, passing a
// sub-VTT into its own construction table, which names this unit's thunks. During `W`'s
// construction and destruction, a call through a base reaches `W`'s overriders, not `Z`'s
// ([class.cdtor]/4).
// PEER: vcall-peer.cpp
// EXIT: 0
#include "vcall-peer.h"
int trace[32];
int n;
void log(int v) { trace[n++] = v; }
W::W() {
  V& base = *this;
  Y& other = *this;
  log(500 + base.x() + other.z() + f());
}
W::~W() {
  Y& other = *this;
  log(600 + other.y() + other.z());
}
int W::f() { return 700 + w; }
int W::y() { return 800 + w; }

template <class... T> int expect(T... want) {
  const int w[] = {want...};
  if (int(sizeof...(want)) != n) return 1;
  for (int i = 0; i < n; ++i)
    if (trace[i] != w[i]) return 1;
  n = 0;
  return 0;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int r = 0;
  {
    W w;
    if (checks.fail_if("expect-51", bool(expect(51, 1248)))) r |= 1;
    if (checks.fail_if("peer-calls", bool(peer_calls(w, w, w) != 705011837))) r |= 2;
    A& a = w;
    Y& y = w;
    if (checks.fail_if("a-f", bool(a.f() != 705 || y.y() != 805 || y.z() != 32))) r |= 4;
  }
  if (checks.fail_if("expect-1437", bool(expect(1437, 72, 154)))) r |= 8;
  V* made = peer_make_w();
  n = 0;
  peer_destroy(made);
  if (checks.fail_if("expect-1437-2", bool(expect(1437, 72, 154)))) r |= 16;
  Z* z = peer_make_z();
  if (checks.fail_if("expect-705307211", bool(expect(51, 1248, 1712) || peer_calls(*z, *z, *z) != 705307211))) r |= 32;
  peer_destroy(z);
  if (checks.fail_if("expect-2306", bool(expect(2306, 1437, 72, 154)))) r |= 64;
  return r;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
