// CHECKS: constrained-rvalue-member nested-lvalue-requirement nested-rvalue-requirement
// CHECKS: trailing-return-constraint const-rvalue-template nonclass-template last-declaration
#include "../coverage-checks.h"
// [dcl.decl.general], [dcl.fct], [temp.pre]: after a ref-qualifier or a trailing return type ending in
// `&&`, `requires` begins the trailing requires-clause; the member's body is its own.
// EXIT: 173
template <class T> struct W {
  int a() && requires (sizeof(T) > 0) { return 1; }
  int b() { return 2; }
  int c() & requires (sizeof(T) > 0) && requires { sizeof(T); } { return 4; }
  int c() && requires (sizeof(T) > 0) && requires { sizeof(T); } { return 8; }
  auto d() -> T&& requires (sizeof(T) > 0) { return static_cast<T&&>(t); }
  int e() { return 16; }
  template <class U> int f() const && requires (sizeof(U) > 0) { return 32; }
  int g() { return 64; }
  T t{};
};
struct S { template <class U> int a() && requires (sizeof(U) > 0) { return 1; } int b() { return 2; } };
template <class T> struct Last { int a() && requires (sizeof(T) > 0) { return 128; } };
int main() {
  W<int> w;
  const int rvalue = W<int>{}.a();
  const int nested_lvalue = w.c();
  const int nested_rvalue = W<int>{}.c();
  const bool trailing_return = w.d() == 0;
  const int const_rvalue = static_cast<const W<int>&&>(w).f<int>();
  const int nonclass = S{}.a<int>();
  const int last = Last<int>{}.a();
  ycxx_test::Checks<7> checks;
  checks.check("constrained-rvalue-member", rvalue == 1);
  checks.check("nested-lvalue-requirement", nested_lvalue == 4);
  checks.check("nested-rvalue-requirement", nested_rvalue == 8);
  checks.check("trailing-return-constraint", trailing_return);
  checks.check("const-rvalue-template", const_rvalue == 32);
  checks.check("nonclass-template", nonclass == 1);
  checks.check("last-declaration", last == 128);
  checks.report();
  if (!checks.passed()) return 1;
  return rvalue + nested_lvalue + nested_rvalue + (trailing_return ? 0 : 99)
       + const_rvalue + nonclass - 1 + last;
}
