// CHECKS: r-value d c-value
#include "../coverage-checks.h"
// #2392: with no operator function selected, a class operand reaches a built-in arithmetic,
// comparison, bitwise or shift operator through its conversion function ([over.match.oper]/3.3,
// /11; [over.built]/13, /17). The candidate's parameters are promoted types, so the operand is
// converted by the conversion function and then promoted or converted.
// EXIT: 0
struct C {
  int v;
  constexpr operator int() const noexcept { return v; }
};
static_assert(C{27} == 27 && 27 == C{27} && C{3} + C{4} == 7 && C{7} % 4 == 3 && (C{1} << 3) == 8);
static_assert(C{2} < 3 && C{5} - 1 == 4 && C{6} / C{2} == 3 && (C{6} & 3) == 2 && 2.5 * C{2} == 5.0);

// The candidate's type follows the conversion function's result.
struct L { constexpr operator long() const { return 1; } };
static_assert(L() == 1 && sizeof(L() + 1) == sizeof(long));
struct F { constexpr operator float() const { return 1.5f; } };
static_assert(F() * 2 == 3.0f && sizeof(F() * 2) == sizeof(float));
struct Bo { constexpr operator bool() const { return true; } };
static_assert(Bo() + 1 == 2 && sizeof(Bo() + 1) == sizeof(int));
struct U { constexpr operator unsigned char() const { return 200; } };
static_assert(U() + U() == 400);

// A reference result, and a conversion function inherited from a base.
struct R {
  int v = 4;
  operator const int&() const { return v; }
};
struct B0 { operator int() const { return 9; } };
struct D : B0 {};

// A dependent operand in a constraint, as `<span>` writes `__constexpr_wrapper_like`: the
// comparison is formed once `T` is known.
template <bool B> struct bc { static constexpr bool value = B; };
struct W {
  static constexpr int value = 0;
  constexpr operator int() const { return 0; }
};
template <class T> concept wrapper_like = bc<T() == T::value>::value;
static_assert(wrapper_like<W>);
static_assert(!wrapper_like<C>);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  R r;
  C c{27};
  checks.check("r-value", bool(r * 2 == 8));
  checks.check("d", bool(D() - 9 == 0));
  checks.check("c-value", bool(c == 27));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
