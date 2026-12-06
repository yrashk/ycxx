// CHECKS: int-lvalue int-rvalue const-int-lvalue char-lvalue char-rvalue
// CHECKS: write-through-forwarding-reference pointer-to-lvalue pointer-to-const-lvalue
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: an `auto&&` parameter of a generic lambda is a forwarding reference: an
// lvalue argument deduces an lvalue reference type and the parameter is an lvalue reference, an rvalue
// argument makes it an rvalue reference ([expr.prim.lambda.closure], [dcl.fct], [temp.deduct.call],
// [dcl.ref]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<8>;

int exercise(Coverage& checks) {
  auto kind = [](auto&& x) {
    if (same<decltype(x), int&>::value) return 1;
    if (same<decltype(x), int&&>::value) return 2;
    if (same<decltype(x), const int&>::value) return 3;
    if (same<decltype(x), char&>::value) return 4;
    if (same<decltype(x), char&&>::value) return 5;
    return 0;
  };
  int i = 0;
  const int k = 1;
  char c = 'c';
  if (checks.fail_if("int-lvalue", kind(i) != 1))
    return 1;
  if (checks.fail_if("int-rvalue", kind(5) != 2))
    return 2;
  if (checks.fail_if("const-int-lvalue", kind(k) != 3))
    return 3;
  if (checks.fail_if("char-lvalue", kind(c) != 4))
    return 4;
  if (checks.fail_if("char-rvalue", kind('d') != 5))
    return 5;
  auto set = [](auto&& x) { x = 9; };
  set(i);
  if (checks.fail_if("write-through-forwarding-reference", i != 9))
    return 7;
  auto addr = [](auto&& x) { return &x; };
  if (checks.fail_if("pointer-to-lvalue", addr(i) != &i))
    return 8;
  if (checks.fail_if("pointer-to-const-lvalue", !same<decltype(addr(k)), const int*>::value))
    return 9;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
