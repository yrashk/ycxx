// CHECKS: explicit-true-cast explicit-false-copy explicit-expression-bool class-template-true class-template-false template-bare-cast template-condition-copy template-condition-cast template-condition-bool constrained-class-copy template-condition-substitution
#include "../coverage-checks.h"
// #1723: `explicit(constant-expression)` on a conversion function ([dcl.fct.spec]/3,
// [class.conv.fct]/2). A true condition makes it explicit, a candidate only in
// direct-initialization ([over.match.copy]/1.2, [over.match.conv]/1.1) and contextual conversion
// to bool ([conv.general]/4); a false one leaves it converting. A condition that depends on a class
// template's parameters is decided per instantiation; one that depends on a conversion function
// template's own parameters, per specialization after deduction ([temp.deduct.general]/5).
template<class T> struct V { T t; };

struct A {
  explicit(true) operator int() const noexcept { return 1; }
  explicit(false) operator long() const noexcept { return 2; }
  explicit(1 + 1 == 2) operator bool() const noexcept { return true; }
};

template<bool B> struct S {
  explicit(B) operator int() const { return B ? 10 : 20; }
};

struct T {
  template<class U> explicit operator U() const { return U(30); }
};

// `<simd>`'s shape: explicit unless the element sizes match ([simd.mask.conv]).
template<int Bytes> struct M {
  template<class U>
  explicit(sizeof(U) != Bytes) operator U() const noexcept { return U(100 + sizeof(U)); }
};

template<int Bytes> struct Mask {
  template<class U> requires(sizeof(U) > 0)
  constexpr explicit(sizeof(U) != Bytes) operator V<U>() const noexcept { return {U(sizeof(U))}; }
};

struct Fallback {
  template<class U>
  explicit(sizeof(U) == sizeof(int) ? 2 : 0) operator U() const { return U(3); }
  operator short() const { return 42; }
};

template<class X> constexpr bool truthy(const X& x) { return x ? true : false; }

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  A a;
  checks.fail_if("explicit-true-cast", (static_cast<int>(a) != 1) ? true : false);
  long l = a;
  checks.fail_if("explicit-false-copy", (l != 2) ? true : false);
  checks.fail_if("explicit-expression-bool", (!truthy(a) || !a) ? true : false);
  S<true> st;
  checks.fail_if("class-template-true", (static_cast<int>(st) != 10) ? true : false);
  int sf = S<false>{};
  checks.fail_if("class-template-false", (sf != 20) ? true : false);
  checks.fail_if("template-bare-cast", (static_cast<short>(T{}) != 30 || static_cast<double>(T{}) != 30.0) ? true : false);
  M<4> m;
  int mi = m;
  checks.fail_if("template-condition-copy", (mi != 104) ? true : false);
  checks.fail_if("template-condition-cast", (static_cast<long long>(m) != 108 || static_cast<char>(m) != 101) ? true : false);
  checks.fail_if("template-condition-bool", (!truthy(M<1>{}) || !M<4>{}) ? true : false);
  V<int> v = Mask<4>{};
  checks.fail_if("constrained-class-copy", (v.t != 4) ? true : false);
  int fallback = Fallback{};  // The exact-match specialization narrows its explicit condition.
  char specialized = Fallback{};
  checks.fail_if("template-condition-substitution", (fallback != 42 || specialized != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
