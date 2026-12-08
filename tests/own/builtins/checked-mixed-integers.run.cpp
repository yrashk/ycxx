// CHECKS: all add-overflow
#include "../coverage-checks.h"
// #2597: the GNU checked add, subtract and multiply builtins take operands of any integral or
// unscoped enumeration type and a pointer to any integer other than bool. They compute the exact
// result, store it converted to the destination's type and return whether that changed it.
// EXIT: 0
using i64 = long long;
using u64 = unsigned long long;
constexpr i64 i64_max = 0x7fffffffffffffffLL, i64_min = -i64_max - 1;
constexpr u64 u64_max = ~0ULL;

enum Small { one = 1, two = 2 };

template <class R, class A, class B>
constexpr bool add(A a, B b, R want, bool overflow) {
  R r{};
  return __builtin_add_overflow(a, b, &r) == overflow && r == want;
}
template <class R, class A, class B>
constexpr bool sub(A a, B b, R want, bool overflow) {
  R r{};
  return __builtin_sub_overflow(a, b, &r) == overflow && r == want;
}
template <class R, class A, class B>
constexpr bool mul(A a, B b, R want, bool overflow) {
  R r{};
  return __builtin_mul_overflow(a, b, &r) == overflow && r == want;
}

// The issue's example: `long long` operands and results, and `int` beside them.
constexpr bool chrono_shape(i64 d) {
  i64 s = 0;
  long a = 2, r = 0;
  return !__builtin_mul_overflow(d, 86400, &s) && s == 172800 && !__builtin_add_overflow(a, 3LL, &r) && r == 5;
}

constexpr bool all(i64 k) {
  return chrono_shape(k + 2) &&
         // Signed operands, at and past the limits of the result.
         add<i64>(i64_max - k, k, i64_max, false) && add<i64>(i64_max, k + 1, i64_min, true) &&
         sub<i64>(i64_min + k, k, i64_min, false) && sub<i64>(i64_min, k + 1, i64_max, true) &&
         mul<i64>(i64_min, k - 1, i64_min, true) && mul<long>(-(k + 7), 6L, -42L, false) &&
         mul<int>(65536, 65536 + k, 0, true) &&
         // Mixed signedness: the exact result decides, whatever the destination's signedness.
         sub<unsigned>(int(k), 1LL, 0xffffffffu, true) && add<unsigned>(-1, 2ULL + u64(k), 1u, false) &&
         mul<i64>(u64(1) << 62, k + 2, i64_min, true) && mul<short>(3UL, -(k + 4LL), short(-12), false) &&
         mul<u64>(u64_max, k + 1, u64_max, false) && mul<u64>(u64_max, k + 2, u64_max - 1, true) &&
         add<i64>(u64(i64_max), k + 1, i64_min, true) && sub<u64>(k, i64_max, u64(i64_min) + 1, true) &&
         // Narrow destinations, and bool, character and enumeration operands.
         add<signed char>(127, k, (signed char)127, false) && add<signed char>(127, true, (signed char)-128, true) &&
         add<unsigned char>('a', two, (unsigned char)'c', false) && mul<char16_t>(u'\xff', 257, char16_t(0xffff), false) &&
         sub<int>(one, two, -1, false) && sub<u64>(false, true, u64_max, true);
}

static_assert(all(0));

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks, int argc, char**) {
  if (checks.fail_if("all", (!all(argc - 1)) ? true : false))
    return 1;
  volatile int stored = 0;
  if (checks.fail_if("add-overflow", (__builtin_add_overflow(argc, 41, &stored) || stored != 42) ? true : false))
    return 2;
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
