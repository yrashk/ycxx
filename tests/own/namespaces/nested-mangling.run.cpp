// CHECKS: a-b-c-peer-h v-peer-k
#include "../coverage-checks.h"
// #153, ι (#337): functions of nested namespaces have the names Clang gives them (Itanium C++ ABI
// §5.1.5, an inline namespace being a component like any other), so ycxx and Clang objects call
// each other.
// PEER: nested-mangling-peer.cpp
// EXIT: 0
namespace a::b { int f(int x) { return x + 1; } }
namespace v::inline w { int g(int x) { return x * 2; } }
namespace a::b::c { int peer_h(int x); }
namespace v::inline w { int peer_k(int x); }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("a-b-c-peer-h", (a::b::c::peer_h(3) != 7) ? true : false);  // the peer calls a::b::f back
  checks.fail_if("v-peer-k", (v::peer_k(5) != 20) ? true : false);       // and v::w::g
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
