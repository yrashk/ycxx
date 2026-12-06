// CHECKS: bytes-b-0 bit-cast-minus halves-low bit-cast-0x0100ffffu bit-cast-0x0100ffff
// CHECKS: bit-cast-negative-1 back-low
#include "../coverage-checks.h"
// [bit.cast], [basic.fundamental] (#328): a signed integer has the bits of its unsigned
// counterpart, as a source, a destination and a class's field. libycxx's `<atomic>` compares an
// `atomic<int>`'s values as bytes this way (`__atomic_const_same`), at run time and in constant
// evaluation.
// EXIT: 0
struct Bytes { unsigned char b[4]; };
struct Halves { short low; signed char third; signed char top; };
struct Wide { long long value; };
struct Pair { unsigned int low; int high; };

using Coverage = ycxx_test::Checks<7>;

constexpr int check(int bias, Coverage* checks = nullptr) {
  const int minus = -2 + bias;  // 0xfffffffe
  const Bytes bytes = __builtin_bit_cast(Bytes, minus);
  if (Coverage::fail_if(checks, "bytes-b-0", bool(bytes.b[0] != 0xfe || bytes.b[1] != 0xff || bytes.b[2] != 0xff || bytes.b[3] != 0xff)) && !checks) return 1;
  if (Coverage::fail_if(checks, "bit-cast-minus", bool(__builtin_bit_cast(int, bytes) != minus)) && !checks) return 2;

  const Halves halves = __builtin_bit_cast(Halves, minus);
  if (Coverage::fail_if(checks, "halves-low", bool(halves.low != -2 || halves.third != -1 || halves.top != -1)) && !checks) return 3;
  const Halves mixed{-1, 0, 1};
  if (Coverage::fail_if(checks, "bit-cast-0x0100ffffu", bool(__builtin_bit_cast(unsigned int, mixed) != 0x0100ffffu)) && !checks) return 4;
  if (Coverage::fail_if(checks, "bit-cast-0x0100ffff", bool(__builtin_bit_cast(int, mixed) != 0x0100ffff)) && !checks) return 5;

  const Pair pair{0xffffffffu, -1 + bias};
  if (Coverage::fail_if(checks, "bit-cast-negative-1", bool(__builtin_bit_cast(Wide, pair).value != -1)) && !checks) return 6;
  const Wide wide{-3LL + bias};
  const Pair back = __builtin_bit_cast(Pair, wide);
  if (Coverage::fail_if(checks, "back-low", bool(back.low != 0xfffffffdu || back.high != -1)) && !checks) return 7;
  return 0;
}
static_assert(check(0) == 0);

int main(int argc, char**) {
  Coverage checks;
  const int status = check(argc - 1, &checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
