// CHECKS: integral-less integral-equal integral-greater float-less float-equivalent float-greater
// CHECKS: float-unordered enum-order pointer-order single-evaluation unsigned-and-long-order
#include "../coverage-checks.h"
// [expr.spaceship]: the built-in three-way comparison of arithmetic, enumeration and pointer
// operands yields a comparison category type of <compare> ([cmp.categories]).
#include "inputs/compare.hpp"

template<class A, class B> constexpr bool same = false;
template<class A> constexpr bool same<A, A> = true;

enum E { e0, e1, e2 };
enum class S : unsigned char { a, b };

// Integral operands, after the usual arithmetic conversions: std::strong_ordering.
static_assert(same<decltype(1 <=> 2), std::strong_ordering>);
static_assert(same<decltype('a' <=> 2L), std::strong_ordering>);
static_assert(same<decltype(true <=> false), std::strong_ordering>);
static_assert((1 <=> 2) == std::strong_ordering::less);
static_assert((2 <=> 2) == std::strong_ordering::equal);
static_assert((3 <=> 2) == std::strong_ordering::greater);
static_assert((1 <=> 2) < 0 && (2 <=> 1) > 0 && (2 <=> 2) == 0);
static_assert((-1 <=> 0L) < 0);
static_assert((1u <=> 2u) < 0);
static_assert((1 <=> 1u) == 0);  // a constant that fits is not narrowed
// [expr.spaceship]: between the shifts and the relational operators.
static_assert(1 <=> 2 < 0 && 2 <=> 2 == 0);
static_assert((1 << 1 <=> 2) == 0 && (1 + 1 <=> 2) == 0);

// Floating operands: std::partial_ordering, unordered for a NaN.
static_assert(same<decltype(1.0 <=> 2.0), std::partial_ordering>);
static_assert(same<decltype(1 <=> 2.0f), std::partial_ordering>);  // integral to floating
static_assert((1.0 <=> 2.0) == std::partial_ordering::less);
static_assert((2.0 <=> 2) == std::partial_ordering::equivalent);
static_assert((2.5f <=> 2.0) == std::partial_ordering::greater);
static_assert((__builtin_nan("") <=> 1.0) == std::partial_ordering::unordered);

// Enumerations: an unscoped one by its promoted value, a scoped one by its underlying type.
static_assert(same<decltype(e0 <=> e1), std::strong_ordering>);
static_assert((e0 <=> e1) < 0 && (e2 <=> 1) > 0 && (1 <=> e1) == 0);
static_assert(same<decltype(S::a <=> S::b), std::strong_ordering>);
static_assert((S::a <=> S::b) < 0 && (S::b <=> S::b) == 0);

// Pointers: converted to their composite pointer type.
int array[3];
static_assert(same<decltype(&array[0] <=> &array[1]), std::strong_ordering>);
static_assert((&array[0] <=> &array[2]) < 0);
static_assert((array + 2 <=> array + 1) > 0);
static_assert((array <=> &array[0]) == 0);  // array-to-pointer
constexpr const int* const_first = &array[0];
static_assert((const_first <=> &array[0]) == 0);  // qualification

int count = 0;
int next() { return ++count; }

std::strong_ordering compare(int a, int b) { return a <=> b; }
std::partial_ordering compare(double a, double b) { return a <=> b; }
std::strong_ordering compare(E a, E b) { return a <=> b; }
std::strong_ordering compare(const int* a, const int* b) { return a <=> b; }

using Coverage = ycxx_test::Checks<11>;

int exercise(Coverage& checks) {
    checks.check("integral-less", !(compare(1, 2) != std::strong_ordering::less));
    checks.check("integral-equal", !(compare(2, 2) != std::strong_ordering::equal));
    checks.check("integral-greater", !(compare(3, 2) != std::strong_ordering::greater));
    checks.check("float-less", !(compare(-1.5, 2.0) != std::partial_ordering::less));
    checks.check("float-equivalent", !(compare(2.0, 2.0) != std::partial_ordering::equivalent));
    checks.check("float-greater", !(compare(4.0, 2.0) != std::partial_ordering::greater));
    double zero = 0.0;
    checks.check("float-unordered", !(compare(zero / zero, 2.0) != std::partial_ordering::unordered));
    checks.check("enum-order", !(compare(e2, e1) <= 0));
    checks.check("pointer-order", !(compare(&array[1], &array[0]) <= 0));
    // Each operand is evaluated once.
    checks.check("single-evaluation", !((next() <=> 100) >= 0 || (100 <=> next()) <= 0 || count != 2));
    unsigned u = 7;
    long l = -1;
    checks.check("unsigned-and-long-order", !((u <=> 7u) != 0 || (l <=> 0L) >= 0));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
