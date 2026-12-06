// CHECKS: expect-130 peer-write os-put expect-51 expect-206 expect-51-2
#include "../coverage-checks.h"
// #1780 Itanium C++ ABI §2.5.3, §2.6, §5.1.4.2: a user class derives from one side of a Clang
// diamond whose virtual base is polymorphic, as `struct Count : std::ostream` does. Its table
// group, VTT and construction table let Clang's base constructor call its own `put` while it runs,
// Clang code call `put` and `sync` through the bases' tables (`sync` through a virtual thunk),
// and Clang's `delete` through the virtual base run its destructor.
// PEER: stream-like-peer.cpp
// EXIT: 0
#include "stream-like-peer.h"
int trace[32];
int n;
void log(int v) { trace[n++] = v; }
Count::Count() { log(50); }
Count::~Count() { log(51); }
int Count::put(int c) { return c + 200 + width; }
int Count::sync() { return int(state) * 10 + width; }

template <class... T> int expect(T... want) {
  const int w[] = {want...};
  if (int(sizeof...(want)) != n) return 1;
  for (int i = 0; i < n; ++i)
    if (trace[i] != w[i]) return 1;
  n = 0;
  return 0;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int r = 0;
  {
    // Os's constructor calls Os::put, not Count::put ([class.cdtor]/4).
    Count c;
    if (checks.fail_if("expect-130", bool(expect(130, 50)))) r |= 1;
    if (checks.fail_if("peer-write", bool(peer_write(c, 1) != 204 || peer_sync(c) != 13))) r |= 2;
    Os& os = c;
    Base& base = c;
    if (checks.fail_if("os-put", bool(os.put(2) != 205 || base.sync() != 13))) r |= 4;
  }
  if (checks.fail_if("expect-51", bool(expect(51, 31, 10)))) r |= 8;
  Count* made = peer_make_count();
  if (checks.fail_if("expect-206", bool(expect(130, 50) || made->put(3) != 206))) r |= 16;
  peer_destroy(made);
  if (checks.fail_if("expect-51-2", bool(expect(51, 31, 10)))) r |= 32;
  return r;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
