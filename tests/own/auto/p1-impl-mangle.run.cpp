// CHECKS: twice peer-check
#include "../coverage-checks.h"
// θ step 1 (#279): the Itanium names of function template specializations whose declared return
// type is a placeholder keep it as `Da` (auto) and `Dc` (decltype(auto)) (Itanium C++ ABI
// §5.1.5.2); the peer, compiled by Clang, calls them by those names.
// PEER: p1-impl-mangle-peer.cpp
template<class T> auto twice(T x) { return x + x; }
template<class T> decltype(auto) first(T& x) { return (x); }
template<class T> const auto& id(const T& x) { return x; }
int peer_check();
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int v = 4;
  checks.fail_if("twice", (twice(3) != 6 || twice(2L) != 4 || first(v) != 4 || id(5) != 5) ? true : false);
  const int final_status = peer_check();
  checks.check("peer-check", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
