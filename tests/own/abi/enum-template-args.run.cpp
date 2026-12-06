// CHECKS: f-result s peer
#include "../coverage-checks.h"
// #774: template arguments of enumeration type in symbols, `L <type> <value> E` with `n` before a
// negative value (Itanium C++ ABI §5.1.5.7). The Clang peer only declares the templates, so its
// calls link against the specializations this object defines.
// PEER: enum-template-args-peer.cpp
// EXIT: 0
enum class K { a, b };
enum U : short { u0, u1 = -3 };
namespace n { enum class N : unsigned char { x = 200 }; }
template<K k> int f() { return k == K::b ? 2 : 1; }
template<U u> int h() { return u; }
template<n::N v> int m() { return int(v); }
template<K k> struct S { static int g() { return f<k>() * 10; } };

int peer();

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result", (f<K::a>() + f<K::b>() != 3 || h<u1>() != -3 || m<n::N::x>() != 200) ? true : false);
  checks.fail_if("s", (S<K::b>::g() != 20) ? true : false);
  const int final_status = peer();
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
