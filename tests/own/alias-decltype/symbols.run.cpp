// CHECKS: call member argument value nested object trailing pack address peer
// #1269 [temp.alias]/2, [dcl.type.decltype], Itanium C++ ABI §5.1.5.3, §5.1.6
// A function template's signature names an alias template whose type is a dependent `decltype`.
// Each specialization reads the alias again with its arguments; its symbol writes the alias's
// `decltype` substituted, as Clang 23 and GCC 16 do. The peer, compiled by Clang, calls them.
// PEER: symbols-peer.cpp
// EXIT: 0
#include "../coverage-checks.h"
#define DEFINE(...) __VA_ARGS__
#include "symbols.h"
long g(int) { return 1; }
long g(int*) { return 2; }

long peer();

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  V v{{1, 2, 3}};
  int k = 0;
  checks.check("call", conv(7) == 1);
  checks.check("member", first(v) == v.a && *first(v) == 1);
  checks.check("argument", by_second(&k) == 2);
  checks.check("value", second(3) == 2);
  checks.check("nested", diff(v) == 4 && sizeof(diff(v)) == sizeof(short));
  checks.check("object", ns::cpo_first(v) == v.a);
  checks.check("trailing", ns::cpo_trailing(v) == v.a + 1);
  checks.check("pack", add(1, 2L) == 3);
  checks.check("address", addr(&k) == nullptr);
  const int final_status = peer() == 13 ? 0 : 3;
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
