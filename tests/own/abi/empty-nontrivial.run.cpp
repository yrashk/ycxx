// CHECKS: peer-by-address peer-parameter-copy peer-calls-main
#include "../coverage-checks.h"
// #641: an empty class not trivial for calls passes by address and returns through the hidden
// result pointer, as a class with data does (Itanium C++ ABI §3.1.2.3, §3.1.3.1): across objects
// of this compiler and Clang, both ways, with an empty base too.
// PEER: empty-nontrivial-peer.cpp
// EXIT: 0
struct E {};
struct N {
  N() = default;
  N(const N&) {}
  ~N() {}
};
struct NB : E {
  ~NB() {}
};

int peer_n(int a, N, int b, NB, int c);
N peer_make_n(int);
NB peer_make_nb(int);
const void* peer_address(N n);
int peer_calls_main();

int main_n(int a, N, int b, NB, int c) { return a * 100 + b * 10 + c; }
N main_make_n(int) { return {}; }
NB main_make_nb(int) { return {}; }
const void* main_address(N n) { return &n; }

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("peer-by-address", peer_n(1, N{}, 2, NB{}, 3) != 123);
  N n = peer_make_n(0);
  NB nb = peer_make_nb(0);
  (void)nb;
  // The parameter is a copy made by the caller, at a distinct address.
  checks.fail_if("peer-parameter-copy", peer_address(n) == &n);
  checks.fail_if("peer-calls-main", peer_calls_main() != 0);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
