// CHECKS: as-bytes at-least tenth operand
#include "../coverage-checks.h"
// [temp.arg.nontype], [expr.cond], [temp.deduct.general]/7: a value-dependent conditional template
// argument in a function template's signature whose alternatives are themselves dependent: a
// template parameter, a named variable, `sizeof(T)` and arithmetic on them. Substitution chooses
// the alternative and evaluates only that one (`<span>`'s `as_bytes`, #209).
// EXIT: 0
using size_t = decltype(sizeof 0);
inline constexpr size_t dynamic_extent = size_t(-1);
template <class T, size_t E> struct sp { static constexpr size_t extent = E; };

template <class T, size_t E>
sp<const char, E == dynamic_extent ? dynamic_extent : sizeof(T) * E> as_bytes(sp<T, E>) { return {}; }
template <class T, size_t E>
sp<char, (E > 2 ? E : 2)> at_least(sp<T, E>) { return {}; }
template <class T, size_t E>
sp<T, (E != 0 ? alignof(T) : 0)> aligned(sp<T, E>) { return {}; }
// The unselected alternative is not evaluated: 10 / E for E == 0.
template <class T, size_t E>
sp<T, (E == 0 ? 0 : 10 / E)> tenth(sp<T, E>) { return {}; }
template <class T, size_t E>
sp<T, (!(E < 4) && sizeof(T) > 1 ? sizeof(T) + E : E)> mixed(sp<T, E>) { return {}; }
template <class T, size_t E>
sp<T, (E == 1 ? 5 : (E == 2 ? E : sizeof(T)))> nested(sp<T, E>) { return {}; }
// A conditional as an operator's operand has its alternatives' type once chosen.
template <class T, size_t E>
sp<T, (E == 1 ? dynamic_extent : sizeof(T)) + 1> operand(sp<T, E>) { return {}; }
template <class T, size_t E>
sp<T, 2 * (E > 4 ? E : 4)> scaled(sp<T, E>) { return {}; }

static_assert(decltype(as_bytes(sp<int, 3>{}))::extent == 3 * sizeof(int));
static_assert(decltype(as_bytes(sp<int, dynamic_extent>{}))::extent == dynamic_extent);
static_assert(decltype(as_bytes(sp<double, 2>{}))::extent == 2 * sizeof(double));
static_assert(decltype(at_least(sp<int, 1>{}))::extent == 2);
static_assert(decltype(at_least(sp<int, 7>{}))::extent == 7);
static_assert(decltype(aligned(sp<double, 1>{}))::extent == alignof(double));
static_assert(decltype(aligned(sp<double, 0>{}))::extent == 0);
static_assert(decltype(tenth(sp<int, 0>{}))::extent == 0);
static_assert(decltype(tenth(sp<int, 5>{}))::extent == 2);
static_assert(decltype(mixed(sp<short, 4>{}))::extent == sizeof(short) + 4);
static_assert(decltype(mixed(sp<char, 4>{}))::extent == 4);
static_assert(decltype(mixed(sp<short, 3>{}))::extent == 3);
static_assert(decltype(nested(sp<int, 1>{}))::extent == 5);
static_assert(decltype(nested(sp<int, 2>{}))::extent == 2);
static_assert(decltype(nested(sp<double, 3>{}))::extent == sizeof(double));
static_assert(decltype(operand(sp<int, 3>{}))::extent == sizeof(int) + 1);
static_assert(decltype(operand(sp<int, 1>{}))::extent == 0);
static_assert(decltype(scaled(sp<int, 7>{}))::extent == 14);
static_assert(decltype(scaled(sp<int, 2>{}))::extent == 8);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("as-bytes", (as_bytes(sp<int, 3>{}).extent != 12 || as_bytes(sp<short, dynamic_extent>{}).extent != dynamic_extent) ? true : false);
  checks.fail_if("at-least", (at_least(sp<int, 5>{}).extent != 5 || at_least(sp<char, 0>{}).extent != 2) ? true : false);
  checks.fail_if("tenth", (tenth(sp<int, 0>{}).extent != 0 || mixed(sp<int, 9>{}).extent != 13) ? true : false);
  checks.fail_if("operand", (operand(sp<char, 2>{}).extent != 2 || scaled(sp<char, 5>{}).extent != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
