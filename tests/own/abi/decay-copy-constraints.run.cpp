// CHECKS: parens peer
#include "../coverage-checks.h"
// #286: function templates whose requires-clause holds a decay-copy ([expr.type.conv]/1),
// mangled as a conversion to the `auto` placeholder (Itanium C++ ABI §5.1.6): `cv Da e` for
// `auto(e)` and `tl Da e E` for `auto{e}`, inside the constraint's `Q` (§5.1.4.5). Clang and GCC
// agree on each name here. The Clang peer only declares the templates, so its calls link
// against the specializations this object defines.
// PEER: decay-copy-constraints-peer.cpp
// EXIT: 0
template<class T> T& lvalue() noexcept;
struct Range { int* begin(); int* data(); };

template<class T> requires requires { auto(lvalue<T>().begin()); } int parens(T&) { return 1; }
template<class T> requires requires { { auto{lvalue<T>().data()} }; } int braces(T&) { return 2; }

int peer();

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Range r;
  checks.fail_if("parens", (parens(r) + braces(r) != 3) ? true : false);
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
