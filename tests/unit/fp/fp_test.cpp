// ycxx.fp (#1997): the software formats against the host's hardware for binary32 and binary64
// (and for `long double`, x87 extended or binary128 where the host has it), and against binary128
// vectors from GCC for aarch64-linux-gnu, which this file ends with.
import std;
import ycxx.fp;
import ycxx.unit;

namespace fp = ycxx::fp;
using ycxx::unit::check;
using u64 = std::uint64_t;
using u32 = std::uint32_t;
using i64 = std::int64_t;

namespace {

struct Arithmetic128 {
  int op;
  u64 xhi, xlo, yhi, ylo, rhi, rlo;
};
struct Narrowing128 {
  u64 xhi, xlo, binary64;
  u32 binary32;
};
struct FromInteger128 {
  u64 vhi, vlo;
  bool is_signed;
  u64 rhi, rlo;
};
struct ToInteger128 {
  u64 xhi, xlo;
  bool is_signed;
  u64 rhi, rlo;
};
struct Literal128 {
  std::string_view spelling;
  u64 hi, lo;
};

std::string hex(fp::Bits b) { return std::format("{:016x}{:016x}", b.hi, b.lo); }

// A literal's digits around the radix point and its exponent, as the lexer passes them.
fp::Bits literal(fp::Format f, std::string_view s) {
  const bool hexadecimal = s.starts_with("0x");
  if (hexadecimal) s.remove_prefix(2);
  const auto marker = s.find_first_of(hexadecimal ? "pP" : "eE");
  const std::string_view mantissa = s.substr(0, marker);
  const std::string_view exponent = marker == s.npos ? std::string_view{} : s.substr(marker + 1);
  const auto point = mantissa.find('.');
  const std::string_view integer = mantissa.substr(0, point);
  const std::string_view fraction = point == mantissa.npos ? std::string_view{} : mantissa.substr(point + 1);
  return fp::literal(f, integer, fraction, exponent, hexadecimal);
}

// A host floating type and its format in ycxx.fp.
template <class T>
struct Host;
template <>
struct Host<float> {
  static constexpr fp::Format format = fp::binary32;
  static fp::Bits bits(float x) { return {std::bit_cast<u32>(x), 0}; }
  static float value(fp::Bits b) { return std::bit_cast<float>(u32(b.lo)); }
};
template <>
struct Host<double> {
  static constexpr fp::Format format = fp::binary64;
  static fp::Bits bits(double x) { return {std::bit_cast<u64>(x), 0}; }
  static double value(fp::Bits b) { return std::bit_cast<double>(b.lo); }
};
// The host's `long double`: binary64 (Apple arm64), x87 extended (x86-64) or binary128 (aarch64
// Linux).
template <>
struct Host<long double> {
  static constexpr int digits = std::numeric_limits<long double>::digits;
  static constexpr fp::Format format = digits == 64 ? fp::x87_extended : digits == 113 ? fp::binary128 : fp::binary64;
  using Bytes = std::array<std::uint8_t, sizeof(long double)>;
  static fp::Bits bits(long double x) {
    const Bytes bytes = std::bit_cast<Bytes>(x);
    fp::Bits b;
    for (std::size_t i = 0; i < format.width() / 8; ++i) (i < 8 ? b.lo : b.hi) |= u64(bytes[i]) << (8 * (i % 8));
    return b;  // without x87's 6 bytes of padding
  }
  static long double value(fp::Bits b) {
    Bytes bytes{};
    for (std::size_t i = 0; i < format.width() / 8; ++i) bytes[i] = std::uint8_t((i < 8 ? b.lo : b.hi) >> (8 * (i % 8)));
    return std::bit_cast<long double>(bytes);
  }
};

// Pseudo-random encodings of `f`, biased toward zero, the subnormals, the largest finite numbers,
// the infinities, values near one and all-ones or sparse significands. No NaNs: the host's NaN
// propagation differs between instruction sets and operand orders.
class Values {
public:
  explicit Values(fp::Format f, u64 seed) : f_(f), random_(seed) {}
  fp::Bits operator()() {
    const u64 max = f_.max_biased();
    u64 exponent;
    switch (random_() % 8) {
      case 0: exponent = 0; break;
      case 1: exponent = 1 + random_() % 3; break;
      case 2: exponent = max - random_() % 3; break;  // `max` itself: an infinity
      case 3: exponent = u64(f_.bias()) + random_() % 5 - 2; break;
      case 4: exponent = u64(f_.bias()) + random_() % 64 - 32; break;
      default: exponent = random_() % max; break;
    }
    const u32 fraction_bits = f_.precision - 1;
    fp::Bits fraction{random_(), random_()};
    switch (random_() % 6) {
      case 0: fraction = {}; break;
      case 1: fraction = {~u64{0}, ~u64{0}}; break;
      case 2: fraction.lo &= 0xff; fraction.hi = 0; break;
      default: break;
    }
    if (fraction_bits < 64) fraction = {fraction.lo & ((u64{1} << fraction_bits) - 1), 0};
    else fraction.hi &= (u64{1} << (fraction_bits - 64)) - 1;
    if (exponent == max) fraction = {};
    u32 at = fraction_bits;
    fp::Bits r = fraction;
    if (f_.explicit_leading) {  // x87: the integer bit agrees with the exponent
      if (exponent != 0) r.lo |= u64{1} << 63;
      at = 64;
    }
    const bool negative = random_() & 1;
    const u64 top = exponent | u64(negative) << f_.exponent_bits;
    if (at >= 64) r.hi |= top << (at - 64);
    else r.lo |= top << at;
    return r;
  }

private:
  fp::Format f_;
  std::mt19937_64 random_;
};

bool same(fp::Format f, fp::Bits a, fp::Bits b) {
  const bool nan_a = fp::is_nan(fp::classify(f, a)), nan_b = fp::is_nan(fp::classify(f, b));
  return nan_a || nan_b ? nan_a == nan_b : a == b;
}

template <class T>
void against_host(int count) {
  using H = Host<T>;
  const fp::Format f = H::format;
  Values values(f, 1997 + sizeof(T));
  for (int i = 0; i < count; ++i) {
    const fp::Bits x = values(), y = i % 4 == 1 ? fp::negate(f, x) : values();
    const T a = H::value(x), b = H::value(y);
    const auto what = [&](std::string_view op, fp::Bits got, fp::Bits want) {
      return std::format("{} {} {} {}: got {}, want {}", std::numeric_limits<T>::digits, hex(x), op, hex(y), hex(got),
                         hex(want));
    };
    const auto expect = [&](std::string_view op, fp::Result got, T want) {
      check(same(f, got.bits, H::bits(want)), what(op, got.bits, H::bits(want)));
    };
    expect("+", fp::add(f, x, y), a + b);
    expect("-", fp::subtract(f, x, y), a - b);
    expect("*", fp::multiply(f, x, y), a * b);
    expect("/", fp::divide(f, x, y), a / b);
    check(fp::compare(f, x, y) == (a <=> b), what("<=>", x, y));
    check((fp::classify(f, x) == fp::Class::zero) == (a == 0), what("zero", x, x));
    check((fp::classify(f, x) == fp::Class::infinity) == std::isinf(a), what("infinity", x, x));
    check((fp::classify(f, x) == fp::Class::subnormal) == (a != 0 && std::fabs(a) < std::numeric_limits<T>::min()), what("subnormal", x, x));
    check(fp::sign(f, x) == std::signbit(a), what("sign", x, x));

    // Conversions to and from the other host formats.
    const auto convert = [&]<class U>(U narrow) {
      using G = Host<U>;
      check(same(G::format, fp::convert(G::format, f, x).bits, G::bits(narrow)), what("to narrower", x, G::bits(narrow)));
      check(same(f, fp::convert(f, G::format, G::bits(narrow)).bits, H::bits(T(narrow))), what("from narrower", x, x));
    };
    if constexpr (!std::same_as<T, float>) convert(static_cast<float>(a));
    if constexpr (std::same_as<T, long double>) convert(static_cast<double>(a));

    // [conv.fpint]: truncation where the host's conversion is defined, and none beyond.
    const auto r = fp::to_integer(f, x, 64, true);
    const T t = std::trunc(a);
    const bool in_range = std::isfinite(a) && t >= T(-0x1p63) && t < T(0x1p63);
    check(r.has_value() == in_range, what("to long long", x, x));
    if (r && in_range) check(i64(r->lo) == static_cast<long long>(a), what("to long long", x, {u64(static_cast<long long>(a)), 0}));
    const u64 n = values().lo >> (1 + i % 63);
    const auto from = fp::from_integer(f, {n, 0}, false).bits;
    check(from == H::bits(static_cast<T>(n)), what("from unsigned long long", from, H::bits(static_cast<T>(n))));
    const auto signed_from = fp::from_integer(f, {u64(-i64(n)), i64(n) > 0 ? ~u64{0} : 0}, true).bits;
    check(signed_from == H::bits(static_cast<T>(-i64(n))), what("from long long", signed_from, H::bits(static_cast<T>(-i64(n)))));

    // [lex.fcon]: a value printed with enough digits reads back as itself.
    if (std::isfinite(a) && !std::signbit(a)) {
      const std::string decimal = std::format("{:.{}e}", a, std::numeric_limits<T>::max_digits10 - 1);
      check(literal(f, decimal) == x, what(decimal, literal(f, decimal), x));
      const std::string hexadecimal = "0x" + std::format("{:a}", a);
      check(literal(f, hexadecimal) == x, what(hexadecimal, literal(f, hexadecimal), x));
    }
  }
}

void binary128_vectors();

void special_values() {
  for (const fp::Format f : {fp::binary32, fp::binary64, fp::x87_extended, fp::binary128}) {
    const fp::Bits q = fp::quiet_nan(f, {0x123, 0}), s = fp::signaling_nan(f, {}), one = fp::from_integer(f, {1, 0}, false).bits;
    const fp::Bits inf = fp::infinity(f, false);
    check(fp::classify(f, q) == fp::Class::quiet_nan && fp::classify(f, s) == fp::Class::signaling_nan, "NaN classes");
    check(fp::classify(f, inf) == fp::Class::infinity && fp::classify(f, fp::negate(f, inf)) == fp::Class::infinity, "infinities");
    check(fp::classify(f, fp::zero(f, true)) == fp::Class::zero && fp::sign(f, fp::zero(f, true)), "negative zero");
    // IEEE 754 §6.2.3: the first NaN operand propagates, a signaling one before a quiet one, quieted.
    const fp::Bits q2 = fp::negate(f, fp::quiet_nan(f, {0x456, 0}));
    check(fp::add(f, q, q2).bits == q && fp::multiply(f, q2, q).bits == q2, "quiet NaN propagation");
    const auto r = fp::add(f, q, s);
    check(fp::classify(f, r.bits) == fp::Class::quiet_nan && r.flags.invalid && fp::add(f, q, s).bits != q, "signaling NaN propagation");
    check(fp::subtract(f, inf, inf).flags.invalid && fp::multiply(f, inf, fp::zero(f, false)).flags.invalid, "invalid");
    check(fp::divide(f, one, fp::zero(f, true)).bits == fp::negate(f, inf) &&
          fp::divide(f, one, fp::zero(f, true)).flags.divide_by_zero, "division by zero");
    // IEEE 754 §6.3: an exact zero sum is +0 unless both operands are -0.
    check(fp::subtract(f, one, one).bits == fp::zero(f, false), "x - x is +0");
    check(fp::add(f, fp::zero(f, true), fp::zero(f, true)).bits == fp::zero(f, true), "-0 + -0 is -0");
    check(fp::compare(f, fp::zero(f, true), fp::zero(f, false)) == std::partial_ordering::equivalent, "-0 == +0");
    check(fp::compare(f, q, q) == std::partial_ordering::unordered, "NaN unordered");
  }
  // GCC's encodings of `__builtin_nansl("")` and `__builtin_nanl("")`.
  check(fp::signaling_nan(fp::binary128, {}) == fp::Bits{0, 0x7fff'4000'0000'0000}, "binary128 nans");
  check(fp::quiet_nan(fp::binary128, {0x123, 0}) == fp::Bits{0x123, 0x7fff'8000'0000'0000}, "binary128 nan");
  check(fp::signaling_nan(fp::x87_extended, {}) == fp::Bits{0xa000'0000'0000'0000, 0x7fff}, "x87 nans");
  check(fp::quiet_nan(fp::x87_extended, {}) == fp::Bits{0xc000'0000'0000'0000, 0x7fff}, "x87 nan");
  // A payload wider than the field keeps its low bits, as GCC's do (GCC 14 for aarch64-linux-gnu).
  check(fp::quiet_nan(fp::binary128, {1, 1}) == fp::Bits{1, 0x7fff'8000'0000'0001}, "binary128 nan, 65-bit payload");
  check(fp::quiet_nan(fp::binary128, {5, u64{1} << 63}) == fp::Bits{5, 0x7fff'8000'0000'0000}, "binary128 nan, 128-bit payload");
  check(fp::signaling_nan(fp::binary128, {0, u64{1} << 47}) == fp::Bits{0, 0x7fff'4000'0000'0000}, "binary128 nans, payload beyond the field");
  check(fp::quiet_nan(fp::binary64, {1, 1}) == fp::Bits{0x7ff8'0000'0000'0001, 0}, "binary64 nan, 65-bit payload");
  // x87's invalid encodings are signaling NaNs; a pseudo-denormal is normal.
  check(fp::classify(fp::x87_extended, {0x4000'0000'0000'0000, 0x3fff}) == fp::Class::signaling_nan, "unnormal");
  check(fp::classify(fp::x87_extended, {0, 0x7fff}) == fp::Class::signaling_nan, "pseudo-infinity");
  check(fp::classify(fp::x87_extended, {0x8000'0000'0000'0000, 0}) == fp::Class::normal, "pseudo-denormal");
  check(fp::compare(fp::x87_extended, {0x8000'0000'0000'0000, 0}, {0x8000'0000'0000'0000, 1}) ==
            std::partial_ordering::equivalent, "a pseudo-denormal equals the least normal number");
  // A NaN converts quieted, its payload aligned at the top of the significand (GCC for aarch64).
  check(fp::convert(fp::binary128, fp::binary64, {0x7ff0'0000'0000'0005, 0}).bits ==
            fp::Bits{0x5000'0000'0000'0000, 0x7fff'8000'0000'0000}, "binary64 sNaN to binary128");
  check(fp::convert(fp::binary64, fp::binary128, {0x123, 0x7fff'8000'0000'0000}).bits == fp::Bits{0x7ff8'0000'0000'0000, 0},
        "binary128 NaN to binary64");
  // The 128-bit integer limits ([conv.fpint]).
  check(fp::to_integer(fp::binary128, {0, 0x407e'0000'0000'0000}, 128, false) == fp::Bits{0, 0x8000'0000'0000'0000}, "2^127");
  check(!fp::to_integer(fp::binary128, {0, 0x407e'0000'0000'0000}, 128, true), "2^127 is no __int128");
  check(fp::to_integer(fp::binary128, {0, 0xc07e'0000'0000'0000}, 128, true) == fp::Bits{0, 0x8000'0000'0000'0000}, "-2^127");
  check(!fp::to_integer(fp::binary128, {0, 0x407f'0000'0000'0000}, 128, false), "2^128");
  check(fp::to_integer(fp::binary128, {0, 0xbffe'0000'0000'0000}, 32, false) == fp::Bits{}, "-0.5 truncates to 0");
}

}  // namespace

int main() {
  special_values();
  against_host<float>(20000);
  against_host<double>(20000);
  against_host<long double>(20000);
  binary128_vectors();
  return ycxx::unit::result("fp");
}

namespace {

// binary128 vectors from GCC 14 for aarch64-linux-gnu, run under qemu-aarch64 (#1997): the
// operations at run time, in libgcc's software floating point, and the literals as the compiler
// rounds them. A NaN result of the arithmetic is written as the positive quiet NaN with payload 0.
// The operands are pseudo-random encodings biased toward the edges of the exponent range, near
// cancellation and near equal exponents; the literals include decimal rounding midpoints, exact
// and perturbed in their 25th digit beyond the midpoint.

constexpr Arithmetic128 arithmetic128[] = {
    {0, 0xc7c4ffffffffffffu, 0xffffffffffffffffu, 0x3ff0000000000000u, 0x0000000000000000u, 0xc7c4ffffffffffffu, 0xffffffffffffffffu},
    {1, 0xc7c4ffffffffffffu, 0xffffffffffffffffu, 0x3ff0000000000000u, 0x0000000000000000u, 0xc7c4ffffffffffffu, 0xffffffffffffffffu},
    {2, 0xc7c4ffffffffffffu, 0xffffffffffffffffu, 0x3ff0000000000000u, 0x0000000000000000u, 0xc7b5ffffffffffffu, 0xffffffffffffffffu},
    {3, 0xc7c4ffffffffffffu, 0xffffffffffffffffu, 0x3ff0000000000000u, 0x0000000000000000u, 0xc7d3ffffffffffffu, 0xffffffffffffffffu},
    {0, 0xbfff000000000000u, 0x0000000000000000u, 0x3fff000000000000u, 0x00000000000000b8u, 0x3f96700000000000u, 0x0000000000000000u},
    {1, 0xbfff000000000000u, 0x0000000000000000u, 0x3fff000000000000u, 0x00000000000000b8u, 0xc000000000000000u, 0x000000000000005cu},
    {2, 0xbfff000000000000u, 0x0000000000000000u, 0x3fff000000000000u, 0x00000000000000b8u, 0xbfff000000000000u, 0x00000000000000b8u},
    {3, 0xbfff000000000000u, 0x0000000000000000u, 0x3fff000000000000u, 0x00000000000000b8u, 0xbffeffffffffffffu, 0xfffffffffffffe90u},
    {0, 0xfa9700000000006du, 0xbcbb9b7e9a319aefu, 0x7a27cd02ed7c0cbdu, 0x00000000c1fa0000u, 0xfa9700000000006du, 0xbcbb9b7e9a319aedu},
    {1, 0xfa9700000000006du, 0xbcbb9b7e9a319aefu, 0x7a27cd02ed7c0cbdu, 0x00000000c1fa0000u, 0xfa9700000000006du, 0xbcbb9b7e9a319af1u},
    {2, 0xfa9700000000006du, 0xbcbb9b7e9a319aefu, 0x7a27cd02ed7c0cbdu, 0x00000000c1fa0000u, 0xffff000000000000u, 0x0000000000000000u},
    {3, 0xfa9700000000006du, 0xbcbb9b7e9a319aefu, 0x7a27cd02ed7c0cbdu, 0x00000000c1fa0000u, 0xc06e1c5061866addu, 0x2cdbed519535cd9fu},
    {0, 0x7962ffffffffffffu, 0xffffffffffffffffu, 0xce980000000000ecu, 0xc72b4c36d0db7fedu, 0x7962ffffffffffffu, 0xffffffffffffffffu},
    {1, 0x7962ffffffffffffu, 0xffffffffffffffffu, 0xce980000000000ecu, 0xc72b4c36d0db7fedu, 0x7962ffffffffffffu, 0xffffffffffffffffu},
    {2, 0x7962ffffffffffffu, 0xffffffffffffffffu, 0xce980000000000ecu, 0xc72b4c36d0db7fedu, 0xffff000000000000u, 0x0000000000000000u},
    {3, 0x7962ffffffffffffu, 0xffffffffffffffffu, 0xce980000000000ecu, 0xc72b4c36d0db7fedu, 0xeac9fffffffffe26u, 0x71a967941448a5b7u},
    {0, 0xfffdb81de71b7d09u, 0x0000000026cd0000u, 0x8000e28856d20e5eu, 0x572a15ed48b3fdc2u, 0xfffdb81de71b7d09u, 0x0000000026cd0000u},
    {1, 0xfffdb81de71b7d09u, 0x0000000026cd0000u, 0x8000e28856d20e5eu, 0x572a15ed48b3fdc2u, 0xfffdb81de71b7d09u, 0x0000000026cd0000u},
    {2, 0xfffdb81de71b7d09u, 0x0000000026cd0000u, 0x8000e28856d20e5eu, 0x572a15ed48b3fdc2u, 0x3fff8574cb2c37dbu, 0x02ce78753046466bu},
    {3, 0xfffdb81de71b7d09u, 0x0000000026cd0000u, 0x8000e28856d20e5eu, 0x572a15ed48b3fdc2u, 0x7fff000000000000u, 0x0000000000000000u},
    {0, 0x8001000000000000u, 0x0000000000000000u, 0x0001000000000000u, 0x000000000000005fu, 0x0000000000000000u, 0x000000000000005fu},
    {1, 0x8001000000000000u, 0x0000000000000000u, 0x0001000000000000u, 0x000000000000005fu, 0x8002000000000000u, 0x0000000000000030u},
    {2, 0x8001000000000000u, 0x0000000000000000u, 0x0001000000000000u, 0x000000000000005fu, 0x8000000000000000u, 0x0000000000000000u},
    {3, 0x8001000000000000u, 0x0000000000000000u, 0x0001000000000000u, 0x000000000000005fu, 0xbffeffffffffffffu, 0xffffffffffffff42u},
    {0, 0x0193d78e2a2f9b10u, 0x000000004eb30000u, 0x0135ffffffffffffu, 0xffffffffffffffffu, 0x0193d78e2a2f9b10u, 0x000000004ebb0000u},
    {1, 0x0193d78e2a2f9b10u, 0x000000004eb30000u, 0x0135ffffffffffffu, 0xffffffffffffffffu, 0x0193d78e2a2f9b10u, 0x000000004eab0000u},
    {2, 0x0193d78e2a2f9b10u, 0x000000004eb30000u, 0x0135ffffffffffffu, 0xffffffffffffffffu, 0x0000000000000000u, 0x0000000000000000u},
    {3, 0x0193d78e2a2f9b10u, 0x000000004eb30000u, 0x0135ffffffffffffu, 0xffffffffffffffffu, 0x405cd78e2a2f9b10u, 0x000000004eb30001u},
    {0, 0x0000000000000017u, 0x459ae6d82ef0bb45u, 0x3fff14bc79e21fbeu, 0xb3afb674d263f401u, 0x3fff14bc79e21fbeu, 0xb3afb674d263f401u},
    {1, 0x0000000000000017u, 0x459ae6d82ef0bb45u, 0x3fff14bc79e21fbeu, 0xb3afb674d263f401u, 0xbfff14bc79e21fbeu, 0xb3afb674d263f401u},
    {2, 0x0000000000000017u, 0x459ae6d82ef0bb45u, 0x3fff14bc79e21fbeu, 0xb3afb674d263f401u, 0x0000000000000019u, 0x282d331725fdbc49u},
    {3, 0x0000000000000017u, 0x459ae6d82ef0bb45u, 0x3fff14bc79e21fbeu, 0xb3afb674d263f401u, 0x0000000000000015u, 0x87318088b1cd9287u},
    {0, 0x000100000000005du, 0xf58b6a5f9c786da9u, 0x7ffe1d57ff03f180u, 0x4899ff11c2f79663u, 0x7ffe1d57ff03f180u, 0x4899ff11c2f79663u},
    {1, 0x000100000000005du, 0xf58b6a5f9c786da9u, 0x7ffe1d57ff03f180u, 0x4899ff11c2f79663u, 0xfffe1d57ff03f180u, 0x4899ff11c2f79663u},
    {2, 0x000100000000005du, 0xf58b6a5f9c786da9u, 0x7ffe1d57ff03f180u, 0x4899ff11c2f79663u, 0x40001d57ff03f1e9u, 0x03423fe7bd7cfbceu},
    {3, 0x000100000000005du, 0xf58b6a5f9c786da9u, 0x7ffe1d57ff03f180u, 0x4899ff11c2f79663u, 0x0000000000000000u, 0x0000000000000000u},
    {0, 0x756e55871886f75eu, 0x28a1e2393381ed30u, 0xf56e55871886f75eu, 0x28a1e2393381edcau, 0xf505340000000000u, 0x0000000000000000u},
    {1, 0x756e55871886f75eu, 0x28a1e2393381ed30u, 0xf56e55871886f75eu, 0x28a1e2393381edcau, 0x756f55871886f75eu, 0x28a1e2393381ed7du},
    {2, 0x756e55871886f75eu, 0x28a1e2393381ed30u, 0xf56e55871886f75eu, 0x28a1e2393381edcau, 0xffff000000000000u, 0x0000000000000000u},
    {3, 0x756e55871886f75eu, 0x28a1e2393381ed30u, 0xf56e55871886f75eu, 0x28a1e2393381edcau, 0xbffeffffffffffffu, 0xffffffffffffff19u},
    {0, 0xf6babf49868fc4b6u, 0x7f30634d239b36bfu, 0x76f9ffffffffffffu, 0xffffffffffffffffu, 0x76f9ffffffffffffu, 0xfffc816cf2e07692u},
    {1, 0xf6babf49868fc4b6u, 0x7f30634d239b36bfu, 0x76f9ffffffffffffu, 0xffffffffffffffffu, 0xf6fa000000000000u, 0x0001bf49868fc4b6u},
    {2, 0xf6babf49868fc4b6u, 0x7f30634d239b36bfu, 0x76f9ffffffffffffu, 0xffffffffffffffffu, 0xffff000000000000u, 0x0000000000000000u},
    {3, 0xf6babf49868fc4b6u, 0x7f30634d239b36bfu, 0x76f9ffffffffffffu, 0xffffffffffffffffu, 0xbfbfbf49868fc4b6u, 0x7f30634d239b36c0u},
    {0, 0x7ffe000000000000u, 0x0000000000000000u, 0x1c3b000000000000u, 0x0000000000000000u, 0x7ffe000000000000u, 0x0000000000000000u},
    {1, 0x7ffe000000000000u, 0x0000000000000000u, 0x1c3b000000000000u, 0x0000000000000000u, 0x7ffe000000000000u, 0x0000000000000000u},
    {2, 0x7ffe000000000000u, 0x0000000000000000u, 0x1c3b000000000000u, 0x0000000000000000u, 0x5c3a000000000000u, 0x0000000000000000u},
    {3, 0x7ffe000000000000u, 0x0000000000000000u, 0x1c3b000000000000u, 0x0000000000000000u, 0x7fff000000000000u, 0x0000000000000000u},
    {0, 0xc070000000000000u, 0x0000000000000000u, 0x2cbd1181f54f1b6bu, 0xfc10536a39343f9du, 0xc070000000000000u, 0x0000000000000000u},
    {1, 0xc070000000000000u, 0x0000000000000000u, 0x2cbd1181f54f1b6bu, 0xfc10536a39343f9du, 0xc070000000000000u, 0x0000000000000000u},
    {2, 0xc070000000000000u, 0x0000000000000000u, 0x2cbd1181f54f1b6bu, 0xfc10536a39343f9du, 0xad2e1181f54f1b6bu, 0xfc10536a39343f9du},
    {3, 0xc070000000000000u, 0x0000000000000000u, 0x2cbd1181f54f1b6bu, 0xfc10536a39343f9du, 0xd3b1df39e0b361deu, 0xa24501d8ec502845u},
    {0, 0xfffd000000000000u, 0x0000000000000000u, 0x7ffd000000000000u, 0x00000000000000bau, 0x7f94740000000000u, 0x0000000000000000u},
    {1, 0xfffd000000000000u, 0x0000000000000000u, 0x7ffd000000000000u, 0x00000000000000bau, 0xfffe000000000000u, 0x000000000000005du},
    {2, 0xfffd000000000000u, 0x0000000000000000u, 0x7ffd000000000000u, 0x00000000000000bau, 0xffff000000000000u, 0x0000000000000000u},
    {3, 0xfffd000000000000u, 0x0000000000000000u, 0x7ffd000000000000u, 0x00000000000000bau, 0xbffeffffffffffffu, 0xfffffffffffffe8cu},
    {0, 0x3fd8d942d8ac9c12u, 0x68c29c22e6ec81aau, 0x3fae42bdb31d6de4u, 0xb8e8620efee2ae3fu, 0x3fd8d942d8ac9c63u, 0x182f637e601abbc3u},
    {1, 0x3fd8d942d8ac9c12u, 0x68c29c22e6ec81aau, 0x3fae42bdb31d6de4u, 0xb8e8620efee2ae3fu, 0x3fd8d942d8ac9bc1u, 0xb955d4c76dbe4791u},
    {2, 0x3fd8d942d8ac9c12u, 0x68c29c22e6ec81aau, 0x3fae42bdb31d6de4u, 0xb8e8620efee2ae3fu, 0x3f882a5263019c7cu, 0xf4d56596d86d1a1bu},
    {3, 0x3fd8d942d8ac9c12u, 0x68c29c22e6ec81aau, 0x3fae42bdb31d6de4u, 0xb8e8620efee2ae3fu, 0x40297764b5ccf8e6u, 0xecbc4a13f75084d4u},
    {0, 0xfffea02ab71ee437u, 0x833a63ba9131343fu, 0xa22d000000000082u, 0x808a9a75bdabb055u, 0xfffea02ab71ee437u, 0x833a63ba9131343fu},
    {1, 0xfffea02ab71ee437u, 0x833a63ba9131343fu, 0xa22d000000000082u, 0x808a9a75bdabb055u, 0xfffea02ab71ee437u, 0x833a63ba9131343fu},
    {2, 0xfffea02ab71ee437u, 0x833a63ba9131343fu, 0xa22d000000000082u, 0x808a9a75bdabb055u, 0x622ca02ab71ee50bu, 0xa9e20f19b8298a39u},
    {3, 0xfffea02ab71ee437u, 0x833a63ba9131343fu, 0xa22d000000000082u, 0x808a9a75bdabb055u, 0x7fff000000000000u, 0x0000000000000000u},
    {0, 0xce7e000000000000u, 0x0000000000000000u, 0xfffdffffffffffffu, 0xffffffffffffffffu, 0xfffdffffffffffffu, 0xffffffffffffffffu},
    {1, 0xce7e000000000000u, 0x0000000000000000u, 0xfffdffffffffffffu, 0xffffffffffffffffu, 0x7ffdffffffffffffu, 0xffffffffffffffffu},
    {2, 0xce7e000000000000u, 0x0000000000000000u, 0xfffdffffffffffffu, 0xffffffffffffffffu, 0x7fff000000000000u, 0x0000000000000000u},
    {3, 0xce7e000000000000u, 0x0000000000000000u, 0xfffdffffffffffffu, 0xffffffffffffffffu, 0x0e7f000000000000u, 0x0000000000000001u},
    {0, 0xc00c000000000000u, 0x0000000000000000u, 0xc00c000000000000u, 0x00000000000000fbu, 0xc00d000000000000u, 0x000000000000007eu},
    {1, 0xc00c000000000000u, 0x0000000000000000u, 0xc00c000000000000u, 0x00000000000000fbu, 0x3fa3f60000000000u, 0x0000000000000000u},
    {2, 0xc00c000000000000u, 0x0000000000000000u, 0xc00c000000000000u, 0x00000000000000fbu, 0x4019000000000000u, 0x00000000000000fbu},
    {3, 0xc00c000000000000u, 0x0000000000000000u, 0xc00c000000000000u, 0x00000000000000fbu, 0x3ffeffffffffffffu, 0xfffffffffffffe0au},
    {0, 0xc001228ee7b181f9u, 0x000000005f550000u, 0xc0000000000000f7u, 0xbaeb7806c59edd00u, 0xc001a28ee7b18274u, 0xdd75bc03c2246e80u},
    {1, 0xc001228ee7b181f9u, 0x000000005f550000u, 0xc0000000000000f7u, 0xbaeb7806c59edd00u, 0xc000451dcf6302fau, 0x451487f9f90b2300u},
    {2, 0xc001228ee7b181f9u, 0x000000005f550000u, 0xc0000000000000f7u, 0xbaeb7806c59edd00u, 0x4002228ee7b18312u, 0x2c08a2051b3623fdu},
    {3, 0xc001228ee7b181f9u, 0x000000005f550000u, 0xc0000000000000f7u, 0xbaeb7806c59edd00u, 0x4000228ee7b180dfu, 0xd3f75dfcb38aa4f5u},
    {0, 0xbffffe5aebcf18d2u, 0x6f51d1ecaa02f263u, 0x2320c241fa7ac604u, 0xa581230adaef3288u, 0xbffffe5aebcf18d2u, 0x6f51d1ecaa02f263u},
    {1, 0xbffffe5aebcf18d2u, 0x6f51d1ecaa02f263u, 0x2320c241fa7ac604u, 0xa581230adaef3288u, 0xbffffe5aebcf18d2u, 0x6f51d1ecaa02f263u},
    {2, 0xbffffe5aebcf18d2u, 0x6f51d1ecaa02f263u, 0x2320c241fa7ac604u, 0xa581230adaef3288u, 0xa321c0cfad78bacbu, 0xb4e5a9efe4f73cfcu},
    {3, 0xbffffe5aebcf18d2u, 0x6f51d1ecaa02f263u, 0x2320c241fa7ac604u, 0xa581230adaef3288u, 0xdcde222b5027fc30u, 0x938f827944d9a2e6u},
    {0, 0xdb1459e89b5779eeu, 0x72a54713a9b86c9du, 0x3ff9e63578c47fa8u, 0x624e220196711d57u, 0xdb1459e89b5779eeu, 0x72a54713a9b86c9du},
    {1, 0xdb1459e89b5779eeu, 0x72a54713a9b86c9du, 0x3ff9e63578c47fa8u, 0x624e220196711d57u, 0xdb1459e89b5779eeu, 0x72a54713a9b86c9du},
    {2, 0xdb1459e89b5779eeu, 0x72a54713a9b86c9du, 0x3ff9e63578c47fa8u, 0x624e220196711d57u, 0xdb0f487beb9f62feu, 0x6357cb51bad17490u},
    {3, 0xdb1459e89b5779eeu, 0x72a54713a9b86c9du, 0x3ff9e63578c47fa8u, 0x624e220196711d57u, 0xdb196c41e9747ad7u, 0xe163b01fab8cc6acu},
    {0, 0x18cb5868097b8e52u, 0x5af01374addcadceu, 0x98cb5868097b8e52u, 0x5af01374addcad9bu, 0x1860980000000000u, 0x0000000000000000u},
    {1, 0x18cb5868097b8e52u, 0x5af01374addcadceu, 0x98cb5868097b8e52u, 0x5af01374addcad9bu, 0x18cc5868097b8e52u, 0x5af01374addcadb4u},
    {2, 0x18cb5868097b8e52u, 0x5af01374addcadceu, 0x98cb5868097b8e52u, 0x5af01374addcad9bu, 0x8000000000000000u, 0x0000000000000000u},
    {3, 0x18cb5868097b8e52u, 0x5af01374addcadceu, 0x98cb5868097b8e52u, 0x5af01374addcad9bu, 0xbfff000000000000u, 0x0000000000000026u},
    {0, 0x0db2b682e1cbd639u, 0x7d32511b3390efd5u, 0x0dd9ffffffffffffu, 0xffffffffffffffffu, 0x0dda0000000001b6u, 0x82e1cbd6397d3251u},
    {1, 0x0db2b682e1cbd639u, 0x7d32511b3390efd5u, 0x0dd9ffffffffffffu, 0xffffffffffffffffu, 0x8dd9fffffffffc92u, 0xfa3c68538d059b5du},
    {2, 0x0db2b682e1cbd639u, 0x7d32511b3390efd5u, 0x0dd9ffffffffffffu, 0xffffffffffffffffu, 0x0000000000000000u, 0x0000000000000000u},
    {3, 0x0db2b682e1cbd639u, 0x7d32511b3390efd5u, 0x0dd9ffffffffffffu, 0xffffffffffffffffu, 0x3fd7b682e1cbd639u, 0x7d32511b3390efd6u},
    {0, 0x8cc80b8ab05d2c71u, 0x96288ccb432aaa69u, 0x8a91ffffffffffffu, 0xffffffffffffffffu, 0x8cc80b8ab05d2c71u, 0x96288ccb432aaa69u},
    {1, 0x8cc80b8ab05d2c71u, 0x96288ccb432aaa69u, 0x8a91ffffffffffffu, 0xffffffffffffffffu, 0x8cc80b8ab05d2c71u, 0x96288ccb432aaa69u},
    {2, 0x8cc80b8ab05d2c71u, 0x96288ccb432aaa69u, 0x8a91ffffffffffffu, 0xffffffffffffffffu, 0x0000000000000000u, 0x0000000000000000u},
    {3, 0x8cc80b8ab05d2c71u, 0x96288ccb432aaa69u, 0x8a91ffffffffffffu, 0xffffffffffffffffu, 0x42350b8ab05d2c71u, 0x96288ccb432aaa6au},
    {0, 0x800000000000006bu, 0x119be96337a67b0fu, 0x0002796be9953375u, 0xb30aa29935c26453u, 0x0002796be9953340u, 0x2a3cade799ef26ccu},
    {1, 0x800000000000006bu, 0x119be96337a67b0fu, 0x0002796be9953375u, 0xb30aa29935c26453u, 0x8002796be99533abu, 0x3bd8974ad195a1dau},
    {2, 0x800000000000006bu, 0x119be96337a67b0fu, 0x0002796be9953375u, 0xb30aa29935c26453u, 0x8000000000000000u, 0x0000000000000000u},
    {3, 0x800000000000006bu, 0x119be96337a67b0fu, 0x0002796be9953375u, 0xb30aa29935c26453u, 0xbfd4227e4a900cd5u, 0x3ac38db895217e0au},
    {0, 0x3ffe6a392f39b284u, 0x0000000064990000u, 0x3ffe6a392f39b284u, 0x0000000064990072u, 0x3fff6a392f39b284u, 0x0000000064990039u},
    {1, 0x3ffe6a392f39b284u, 0x0000000064990000u, 0x3ffe6a392f39b284u, 0x0000000064990072u, 0xbf94c80000000000u, 0x0000000000000000u},
    {2, 0x3ffe6a392f39b284u, 0x0000000064990000u, 0x3ffe6a392f39b284u, 0x0000000064990072u, 0x3ffe0042e32a9ea2u, 0x85aab9a2785ed2f0u},
    {3, 0x3ffe6a392f39b284u, 0x0000000064990000u, 0x3ffe6a392f39b284u, 0x0000000064990072u, 0x3ffeffffffffffffu, 0xffffffffffffff5fu},
    {0, 0x0001ffffffffffffu, 0xffffffffffffffffu, 0x002f96ad55a91a02u, 0x0000000057680000u, 0x002f96ad55a91a0au, 0x0000000057680000u},
    {1, 0x0001ffffffffffffu, 0xffffffffffffffffu, 0x002f96ad55a91a02u, 0x0000000057680000u, 0x802f96ad55a919fau, 0x0000000057680000u},
    {2, 0x0001ffffffffffffu, 0xffffffffffffffffu, 0x002f96ad55a91a02u, 0x0000000057680000u, 0x0000000000000000u, 0x0000000000000000u},
    {3, 0x0001ffffffffffffu, 0xffffffffffffffffu, 0x002f96ad55a91a02u, 0x0000000057680000u, 0x3fd1424cc8ae0683u, 0xcb9b2db70c9080afu},
    {0, 0x3b15000000000000u, 0x0000000000000000u, 0x8003ffffffffffffu, 0xffffffffffffffffu, 0x3b15000000000000u, 0x0000000000000000u},
    {1, 0x3b15000000000000u, 0x0000000000000000u, 0x8003ffffffffffffu, 0xffffffffffffffffu, 0x3b15000000000000u, 0x0000000000000000u},
    {2, 0x3b15000000000000u, 0x0000000000000000u, 0x8003ffffffffffffu, 0xffffffffffffffffu, 0x8000000000000000u, 0x0000000000000000u},
    {3, 0x3b15000000000000u, 0x0000000000000000u, 0x8003ffffffffffffu, 0xffffffffffffffffu, 0xfb10000000000000u, 0x0000000000000001u},
    {0, 0x2b46ffffffffffffu, 0xffffffffffffffffu, 0xc01effffffffffffu, 0xffffffffffffffffu, 0xc01effffffffffffu, 0xffffffffffffffffu},
    {1, 0x2b46ffffffffffffu, 0xffffffffffffffffu, 0xc01effffffffffffu, 0xffffffffffffffffu, 0x401effffffffffffu, 0xffffffffffffffffu},
    {2, 0x2b46ffffffffffffu, 0xffffffffffffffffu, 0xc01effffffffffffu, 0xffffffffffffffffu, 0xab66ffffffffffffu, 0xfffffffffffffffeu},
    {3, 0x2b46ffffffffffffu, 0xffffffffffffffffu, 0xc01effffffffffffu, 0xffffffffffffffffu, 0xab27000000000000u, 0x0000000000000000u},
    {0, 0xd171fbbb463c77d3u, 0x6b7252f506af9bfcu, 0xd171fbbb463c77d3u, 0x6b7252f506af9b17u, 0xd172fbbb463c77d3u, 0x6b7252f506af9b8au},
    {1, 0xd171fbbb463c77d3u, 0x6b7252f506af9bfcu, 0xd171fbbb463c77d3u, 0x6b7252f506af9b17u, 0xd108ca0000000000u, 0x0000000000000000u},
    {2, 0xd171fbbb463c77d3u, 0x6b7252f506af9bfcu, 0xd171fbbb463c77d3u, 0x6b7252f506af9b17u, 0x62e4f77fa899991du, 0xcd22e7c76cf366e8u},
    {3, 0xd171fbbb463c77d3u, 0x6b7252f506af9bfcu, 0xd171fbbb463c77d3u, 0x6b7252f506af9b17u, 0x3fff000000000000u, 0x0000000000000073u},
    {0, 0x3fb3ffffffffffffu, 0xffffffffffffffffu, 0xbf58273c7f8434bcu, 0x2ce50c5e474b93d5u, 0x3fb3ffffffffffffu, 0xffffffffffdb186fu},
    {1, 0x3fb3ffffffffffffu, 0xffffffffffffffffu, 0xbf58273c7f8434bcu, 0x2ce50c5e474b93d5u, 0x3fb4000000000000u, 0x00000000001273c7u},
    {2, 0x3fb3ffffffffffffu, 0xffffffffffffffffu, 0xbf58273c7f8434bcu, 0x2ce50c5e474b93d5u, 0xbf0d273c7f8434bcu, 0x2ce50c5e474b93d4u},
    {3, 0x3fb3ffffffffffffu, 0xffffffffffffffffu, 0xbf58273c7f8434bcu, 0x2ce50c5e474b93d5u, 0xc05abbf4ca9ea1f4u, 0x8e1c3f78651af1aeu},
    {0, 0x00020000000000e5u, 0x1bf5b3cab644f462u, 0x7ffc14f60b351dbbu, 0x00221d9d7b537940u, 0x7ffc14f60b351dbbu, 0x00221d9d7b537940u},
    {1, 0x00020000000000e5u, 0x1bf5b3cab644f462u, 0x7ffc14f60b351dbbu, 0x00221d9d7b537940u, 0xfffc14f60b351dbbu, 0x00221d9d7b537940u},
    {2, 0x00020000000000e5u, 0x1bf5b3cab644f462u, 0x7ffc14f60b351dbbu, 0x00221d9d7b537940u, 0x3fff14f60b351eb2u, 0xde79e94bc0bf462au},
    {3, 0x00020000000000e5u, 0x1bf5b3cab644f462u, 0x7ffc14f60b351dbbu, 0x00221d9d7b537940u, 0x0000000000000000u, 0x0000000000000000u},
    {0, 0xfffeba40a91b83f5u, 0xfbb60192cdb3e9b2u, 0x0002e151ff7fca0bu, 0x00000000d48c0000u, 0xfffeba40a91b83f5u, 0xfbb60192cdb3e9b2u},
    {1, 0xfffeba40a91b83f5u, 0xfbb60192cdb3e9b2u, 0x0002e151ff7fca0bu, 0x00000000d48c0000u, 0xfffeba40a91b83f5u, 0xfbb60192cdb3e9b2u},
    {2, 0xfffeba40a91b83f5u, 0xfbb60192cdb3e9b2u, 0x0002e151ff7fca0bu, 0x00000000d48c0000u, 0xc0029fc092cab01bu, 0x210a8a4ed9167c1bu},
    {3, 0xfffeba40a91b83f5u, 0xfbb60192cdb3e9b2u, 0x0002e151ff7fca0bu, 0x00000000d48c0000u, 0xffff000000000000u, 0x0000000000000000u},
    {0, 0x800354890ca7a30eu, 0xb8275d981ca7efc8u, 0x800354890ca7a30eu, 0xb8275d981ca7ef59u, 0x800454890ca7a30eu, 0xb8275d981ca7ef90u},
    {1, 0x800354890ca7a30eu, 0xb8275d981ca7efc8u, 0x800354890ca7a30eu, 0xb8275d981ca7ef59u, 0x8000000000000000u, 0x00000000000001bcu},
    {2, 0x800354890ca7a30eu, 0xb8275d981ca7efc8u, 0x800354890ca7a30eu, 0xb8275d981ca7ef59u, 0x0000000000000000u, 0x0000000000000000u},
    {3, 0x800354890ca7a30eu, 0xb8275d981ca7efc8u, 0x800354890ca7a30eu, 0xb8275d981ca7ef59u, 0x3fff000000000000u, 0x0000000000000053u},
    {0, 0x88a57a52e88c3cd2u, 0x9620649d499e502bu, 0x084a6f983a59f086u, 0x462e4081e78fa2e7u, 0x88a57a52e88c3cd2u, 0x9620649d49705d24u},
    {1, 0x88a57a52e88c3cd2u, 0x9620649d499e502bu, 0x084a6f983a59f086u, 0x462e4081e78fa2e7u, 0x88a57a52e88c3cd2u, 0x9620649d49cc4332u},
    {2, 0x88a57a52e88c3cd2u, 0x9620649d499e502bu, 0x084a6f983a59f086u, 0x462e4081e78fa2e7u, 0x8000000000000000u, 0x0000000000000000u},
    {3, 0x88a57a52e88c3cd2u, 0x9620649d499e502bu, 0x084a6f983a59f086u, 0x462e4081e78fa2e7u, 0xc05a0778d75d1196u, 0x76a086921b36e918u},
    {0, 0x7ffeffffffffffffu, 0xffffffffffffffffu, 0xaf5ffe3209380becu, 0x0000000023a30000u, 0x7ffeffffffffffffu, 0xffffffffffffffffu},
    {1, 0x7ffeffffffffffffu, 0xffffffffffffffffu, 0xaf5ffe3209380becu, 0x0000000023a30000u, 0x7ffeffffffffffffu, 0xffffffffffffffffu},
    {2, 0x7ffeffffffffffffu, 0xffffffffffffffffu, 0xaf5ffe3209380becu, 0x0000000023a30000u, 0xef5ffe3209380becu, 0x0000000023a2ffffu},
    {3, 0x7ffeffffffffffffu, 0xffffffffffffffffu, 0xaf5ffe3209380becu, 0x0000000023a30000u, 0xffff000000000000u, 0x0000000000000000u},
    {0, 0x7ffe28439b74fb9bu, 0x0000000077570000u, 0x1e2b000000000000u, 0x0000000000000000u, 0x7ffe28439b74fb9bu, 0x0000000077570000u},
    {1, 0x7ffe28439b74fb9bu, 0x0000000077570000u, 0x1e2b000000000000u, 0x0000000000000000u, 0x7ffe28439b74fb9bu, 0x0000000077570000u},
    {2, 0x7ffe28439b74fb9bu, 0x0000000077570000u, 0x1e2b000000000000u, 0x0000000000000000u, 0x5e2a28439b74fb9bu, 0x0000000077570000u},
    {3, 0x7ffe28439b74fb9bu, 0x0000000077570000u, 0x1e2b000000000000u, 0x0000000000000000u, 0x7fff000000000000u, 0x0000000000000000u},
    {0, 0xbfffffffffffffffu, 0xffffffffffffffffu, 0xbfffffffffffffffu, 0xffffffffffffff8fu, 0xc000ffffffffffffu, 0xffffffffffffffc7u},
    {1, 0xbfffffffffffffffu, 0xffffffffffffffffu, 0xbfffffffffffffffu, 0xffffffffffffff8fu, 0xbf95c00000000000u, 0x0000000000000000u},
    {2, 0xbfffffffffffffffu, 0xffffffffffffffffu, 0xbfffffffffffffffu, 0xffffffffffffff8fu, 0x4000ffffffffffffu, 0xffffffffffffff8eu},
    {3, 0xbfffffffffffffffu, 0xffffffffffffffffu, 0xbfffffffffffffffu, 0xffffffffffffff8fu, 0x3fff000000000000u, 0x0000000000000038u},
    {0, 0xc8f2000000000000u, 0x0000000000000000u, 0x48ad000000000093u, 0xf4231ce12176dc70u, 0xc8f1ffffffffffffu, 0xffffeffffffffff7u},
    {1, 0xc8f2000000000000u, 0x0000000000000000u, 0x48ad000000000093u, 0xf4231ce12176dc70u, 0xc8f2000000000000u, 0x0000080000000005u},
    {2, 0xc8f2000000000000u, 0x0000000000000000u, 0x48ad000000000093u, 0xf4231ce12176dc70u, 0xd1a0000000000093u, 0xf4231ce12176dc70u},
    {3, 0xc8f2000000000000u, 0x0000000000000000u, 0x48ad000000000093u, 0xf4231ce12176dc70u, 0xc043fffffffffed8u, 0x17b9c63e6816d96cu},
    {0, 0xbfffd9b4387bcd8bu, 0xc1c7e69446e938d0u, 0x8003000000000000u, 0x0000000000000000u, 0xbfffd9b4387bcd8bu, 0xc1c7e69446e938d0u},
    {1, 0xbfffd9b4387bcd8bu, 0xc1c7e69446e938d0u, 0x8003000000000000u, 0x0000000000000000u, 0xbfffd9b4387bcd8bu, 0xc1c7e69446e938d0u},
    {2, 0xbfffd9b4387bcd8bu, 0xc1c7e69446e938d0u, 0x8003000000000000u, 0x0000000000000000u, 0x0003d9b4387bcd8bu, 0xc1c7e69446e938d0u},
    {3, 0xbfffd9b4387bcd8bu, 0xc1c7e69446e938d0u, 0x8003000000000000u, 0x0000000000000000u, 0x7ffbd9b4387bcd8bu, 0xc1c7e69446e938d0u},
    {0, 0xd57bb5c60677fa31u, 0x000000009bc90000u, 0x740caa8eafab091eu, 0xdcd8d3ae880dd88cu, 0x740caa8eafab091eu, 0xdcd8d3ae880dd88cu},
    {1, 0xd57bb5c60677fa31u, 0x000000009bc90000u, 0x740caa8eafab091eu, 0xdcd8d3ae880dd88cu, 0xf40caa8eafab091eu, 0xdcd8d3ae880dd88cu},
    {2, 0xd57bb5c60677fa31u, 0x000000009bc90000u, 0x740caa8eafab091eu, 0xdcd8d3ae880dd88cu, 0xffff000000000000u, 0x0000000000000000u},
    {3, 0xd57bb5c60677fa31u, 0x000000009bc90000u, 0x740caa8eafab091eu, 0xdcd8d3ae880dd88cu, 0xa16e06bb3eb07a99u, 0x5fcf661be6a39e32u},
    {0, 0x483f9d55be79ff62u, 0xb15667e29cae941cu, 0x483f9d55be79ff62u, 0xb15667e29cae948bu, 0x48409d55be79ff62u, 0xb15667e29cae9454u},
    {1, 0x483f9d55be79ff62u, 0xb15667e29cae941cu, 0x483f9d55be79ff62u, 0xb15667e29cae948bu, 0xc7d5bc0000000000u, 0x0000000000000000u},
    {2, 0x483f9d55be79ff62u, 0xb15667e29cae941cu, 0x483f9d55be79ff62u, 0xb15667e29cae948bu, 0x50804daee2a6d660u, 0xac7a3befe9a027a2u},
    {3, 0x483f9d55be79ff62u, 0xb15667e29cae941cu, 0x483f9d55be79ff62u, 0xb15667e29cae948bu, 0x3ffeffffffffffffu, 0xffffffffffffff77u},
    {0, 0x180da900b9b9cd94u, 0x85ee0f5d59155b0fu, 0x17aeca76501b0d8cu, 0x8e011fe66ae7d897u, 0x180da900b9b9cd94u, 0x85ee0f5d5918effcu},
    {1, 0x180da900b9b9cd94u, 0x85ee0f5d59155b0fu, 0x17aeca76501b0d8cu, 0x8e011fe66ae7d897u, 0x180da900b9b9cd94u, 0x85ee0f5d5911c622u},
    {2, 0x180da900b9b9cd94u, 0x85ee0f5d59155b0fu, 0x17aeca76501b0d8cu, 0x8e011fe66ae7d897u, 0x0000000000000000u, 0x0000000000000000u},
    {3, 0x180da900b9b9cd94u, 0x85ee0f5d59155b0fu, 0x17aeca76501b0d8cu, 0x8e011fe66ae7d897u, 0x405ddaa2261dbda9u, 0xa1beb2a0ea582defu},
    {0, 0xbffd000000000000u, 0x0000000000000000u, 0xb5e814c26548f819u, 0x8f7063a533ed4fa9u, 0xbffd000000000000u, 0x0000000000000000u},
    {1, 0xbffd000000000000u, 0x0000000000000000u, 0xb5e814c26548f819u, 0x8f7063a533ed4fa9u, 0xbffd000000000000u, 0x0000000000000000u},
    {2, 0xbffd000000000000u, 0x0000000000000000u, 0xb5e814c26548f819u, 0x8f7063a533ed4fa9u, 0x35e614c26548f819u, 0x8f7063a533ed4fa9u},
    {3, 0xbffd000000000000u, 0x0000000000000000u, 0xb5e814c26548f819u, 0x8f7063a533ed4fa9u, 0x4a13d99875e0f417u, 0x50fd74f5335442d5u},
    {0, 0x74169f8a601855ccu, 0x8f240cc754ba9667u, 0x3ffea9a5cb639dfcu, 0x0000000060230000u, 0x74169f8a601855ccu, 0x8f240cc754ba9667u},
    {1, 0x74169f8a601855ccu, 0x8f240cc754ba9667u, 0x3ffea9a5cb639dfcu, 0x0000000060230000u, 0x74169f8a601855ccu, 0x8f240cc754ba9667u},
    {2, 0x74169f8a601855ccu, 0x8f240cc754ba9667u, 0x3ffea9a5cb639dfcu, 0x0000000060230000u, 0x74165974ebee61a3u, 0xa28981d1cf348c40u},
    {3, 0x74169f8a601855ccu, 0x8f240cc754ba9667u, 0x3ffea9a5cb639dfcu, 0x0000000060230000u, 0x7416f3d7a9e7b0e4u, 0x857fc19bf7d96413u},
    {0, 0x40618a7b982c78c3u, 0xe23d98b80afe70f2u, 0xc0618a7b982c78c3u, 0xe23d98b80afe7083u, 0x3ff7bc0000000000u, 0x0000000000000000u},
    {1, 0x40618a7b982c78c3u, 0xe23d98b80afe70f2u, 0xc0618a7b982c78c3u, 0xe23d98b80afe7083u, 0x40628a7b982c78c3u, 0xe23d98b80afe70bau},
    {2, 0x40618a7b982c78c3u, 0xe23d98b80afe70f2u, 0xc0618a7b982c78c3u, 0xe23d98b80afe7083u, 0xc0c42ff0560a3c75u, 0xebe1ad1f339a8062u},
    {3, 0x40618a7b982c78c3u, 0xe23d98b80afe70f2u, 0xc0618a7b982c78c3u, 0xe23d98b80afe7083u, 0xbfff000000000000u, 0x0000000000000048u},
    {0, 0xfffc000000000000u, 0x0000000000000000u, 0x7f8e14830e4d7900u, 0x0000000073cb0000u, 0xfffbffffffffffffu, 0xfffffffffffffff7u},
    {1, 0xfffc000000000000u, 0x0000000000000000u, 0x7f8e14830e4d7900u, 0x0000000073cb0000u, 0xfffc000000000000u, 0x0000000000000004u},
    {2, 0xfffc000000000000u, 0x0000000000000000u, 0x7f8e14830e4d7900u, 0x0000000073cb0000u, 0xffff000000000000u, 0x0000000000000000u},
    {3, 0xfffc000000000000u, 0x0000000000000000u, 0x7f8e14830e4d7900u, 0x0000000073cb0000u, 0xc06cda04f212ed06u, 0x0dc14aa664d87764u},
    {0, 0x61ba1e2bbd8ce131u, 0x934d8c9a3c8f94b3u, 0xfffcedb9951c7d30u, 0xf4c4e9ba3d1b09cau, 0xfffcedb9951c7d30u, 0xf4c4e9ba3d1b09cau},
    {1, 0x61ba1e2bbd8ce131u, 0x934d8c9a3c8f94b3u, 0xfffcedb9951c7d30u, 0xf4c4e9ba3d1b09cau, 0x7ffcedb9951c7d30u, 0xf4c4e9ba3d1b09cau},
    {2, 0x61ba1e2bbd8ce131u, 0x934d8c9a3c8f94b3u, 0xfffcedb9951c7d30u, 0xf4c4e9ba3d1b09cau, 0xffff000000000000u, 0x0000000000000000u},
    {3, 0x61ba1e2bbd8ce131u, 0x934d8c9a3c8f94b3u, 0xfffcedb9951c7d30u, 0xf4c4e9ba3d1b09cau, 0xa1bc28c36d0ea1edu, 0x92a94848bfb45d64u},
    {0, 0x0001a3f8d9385795u, 0xbf108974a899627au, 0x5974000000000000u, 0x0000000000000000u, 0x5974000000000000u, 0x0000000000000000u},
    {1, 0x0001a3f8d9385795u, 0xbf108974a899627au, 0x5974000000000000u, 0x0000000000000000u, 0xd974000000000000u, 0x0000000000000000u},
    {2, 0x0001a3f8d9385795u, 0xbf108974a899627au, 0x5974000000000000u, 0x0000000000000000u, 0x1976a3f8d9385795u, 0xbf108974a899627au},
    {3, 0x0001a3f8d9385795u, 0xbf108974a899627au, 0x5974000000000000u, 0x0000000000000000u, 0x0000000000000000u, 0x0000000000000000u},
    {0, 0x7050cab406fd5849u, 0x20765ba05bdd90b9u, 0x7050cab406fd5849u, 0x20765ba05bdd90bbu, 0x7051cab406fd5849u, 0x20765ba05bdd90bau},
    {1, 0x7050cab406fd5849u, 0x20765ba05bdd90b9u, 0x7050cab406fd5849u, 0x20765ba05bdd90bbu, 0xefe1000000000000u, 0x0000000000000000u},
    {2, 0x7050cab406fd5849u, 0x20765ba05bdd90b9u, 0x7050cab406fd5849u, 0x20765ba05bdd90bbu, 0x7fff000000000000u, 0x0000000000000000u},
    {3, 0x7050cab406fd5849u, 0x20765ba05bdd90b9u, 0x7050cab406fd5849u, 0x20765ba05bdd90bbu, 0x3ffeffffffffffffu, 0xfffffffffffffffeu},
    {0, 0x1baa9e51c1701187u, 0x7c76e4bfdc0e7064u, 0x1b688cbe07411c3du, 0xd0c197d0ea053145u, 0x1baa9e51c1701187u, 0x7c7747ef5ddeb773u},
    {1, 0x1baa9e51c1701187u, 0x7c76e4bfdc0e7064u, 0x1b688cbe07411c3du, 0xd0c197d0ea053145u, 0x1baa9e51c1701187u, 0x7c7681905a3e2955u},
    {2, 0x1baa9e51c1701187u, 0x7c76e4bfdc0e7064u, 0x1b688cbe07411c3du, 0xd0c197d0ea053145u, 0x0000000000000000u, 0x0000000000000000u},
    {3, 0x1baa9e51c1701187u, 0x7c76e4bfdc0e7064u, 0x1b688cbe07411c3du, 0xd0c197d0ea053145u, 0x40410b5778d9d9c0u, 0xb7a8d4bdfa7a5d5au},
    {0, 0xbffecda453e2bda7u, 0x0000000056660000u, 0x511c0000000000e6u, 0x0ccd0b4dcb6006b3u, 0x511c0000000000e6u, 0x0ccd0b4dcb6006b3u},
    {1, 0xbffecda453e2bda7u, 0x0000000056660000u, 0x511c0000000000e6u, 0x0ccd0b4dcb6006b3u, 0xd11c0000000000e6u, 0x0ccd0b4dcb6006b3u},
    {2, 0xbffecda453e2bda7u, 0x0000000056660000u, 0x511c0000000000e6u, 0x0ccd0b4dcb6006b3u, 0xd11bcda453e2bf45u, 0xd8b8d29ee0ac244du},
    {3, 0xbffecda453e2bda7u, 0x0000000056660000u, 0x511c0000000000e6u, 0x0ccd0b4dcb6006b3u, 0xaee1cda453e2bc08u, 0x27472d6340eb502fu},
    {0, 0xd06d95e748652eb5u, 0x341d48c3e938e9a8u, 0xc00029bfe32644c9u, 0x68909da0a9e81a00u, 0xd06d95e748652eb5u, 0x341d48c3e938e9a8u},
    {1, 0xd06d95e748652eb5u, 0x341d48c3e938e9a8u, 0xc00029bfe32644c9u, 0x68909da0a9e81a00u, 0xd06d95e748652eb5u, 0x341d48c3e938e9a8u},
    {2, 0xd06d95e748652eb5u, 0x341d48c3e938e9a8u, 0xc00029bfe32644c9u, 0x68909da0a9e81a00u, 0x506ed81992b52945u, 0x51b570a97ef72158u},
    {3, 0xd06d95e748652eb5u, 0x341d48c3e938e9a8u, 0xc00029bfe32644c9u, 0x68909da0a9e81a00u, 0x506c5cfd26ab429fu, 0x890e82a64d29614bu},
    {0, 0xbff7000000000000u, 0x0000000000000000u, 0xbff7000000000000u, 0x0000000000000052u, 0xbff8000000000000u, 0x0000000000000029u},
    {1, 0xbff7000000000000u, 0x0000000000000000u, 0xbff7000000000000u, 0x0000000000000052u, 0x3f8d480000000000u, 0x0000000000000000u},
    {2, 0xbff7000000000000u, 0x0000000000000000u, 0xbff7000000000000u, 0x0000000000000052u, 0x3fef000000000000u, 0x0000000000000052u},
    {3, 0xbff7000000000000u, 0x0000000000000000u, 0xbff7000000000000u, 0x0000000000000052u, 0x3ffeffffffffffffu, 0xffffffffffffff5cu},
    {0, 0x8003d9f34ad53e2au, 0x3b0cc65c03665ed6u, 0x80000000000000f1u, 0x06b941a56d90e83cu, 0x8003d9f34ad53e66u, 0x7cbb16c55eca98e5u},
    {1, 0x8003d9f34ad53e2au, 0x3b0cc65c03665ed6u, 0x80000000000000f1u, 0x06b941a56d90e83cu, 0x8003d9f34ad53dedu, 0xf95e75f2a80224c7u},
    {2, 0x8003d9f34ad53e2au, 0x3b0cc65c03665ed6u, 0x80000000000000f1u, 0x06b941a56d90e83cu, 0x0000000000000000u, 0x0000000000000000u},
    {3, 0x8003d9f34ad53e2au, 0x3b0cc65c03665ed6u, 0x80000000000000f1u, 0x06b941a56d90e83cu, 0x4029f764fd01533du, 0x1ffd86a2818ccf2cu},
    {0, 0x000100000000000du, 0x3fe152dbbceac6abu, 0xc6d8ffffffffffffu, 0xffffffffffffffffu, 0xc6d8ffffffffffffu, 0xffffffffffffffffu},
    {1, 0x000100000000000du, 0x3fe152dbbceac6abu, 0xc6d8ffffffffffffu, 0xffffffffffffffffu, 0x46d8ffffffffffffu, 0xffffffffffffffffu},
    {2, 0x000100000000000du, 0x3fe152dbbceac6abu, 0xc6d8ffffffffffffu, 0xffffffffffffffffu, 0x86db00000000000du, 0x3fe152dbbceac6aau},
    {3, 0x000100000000000du, 0x3fe152dbbceac6abu, 0xc6d8ffffffffffffu, 0xffffffffffffffffu, 0x8000000000000000u, 0x0000000000000000u},
    {0, 0x0001d0aaf97215f8u, 0x87211deead1c8fd3u, 0x3fdf000000000000u, 0x0000000000000000u, 0x3fdf000000000000u, 0x0000000000000000u},
    {1, 0x0001d0aaf97215f8u, 0x87211deead1c8fd3u, 0x3fdf000000000000u, 0x0000000000000000u, 0xbfdf000000000000u, 0x0000000000000000u},
    {2, 0x0001d0aaf97215f8u, 0x87211deead1c8fd3u, 0x3fdf000000000000u, 0x0000000000000000u, 0x000000000001d0aau, 0xf97215f887211defu},
    {3, 0x0001d0aaf97215f8u, 0x87211deead1c8fd3u, 0x3fdf000000000000u, 0x0000000000000000u, 0x0021d0aaf97215f8u, 0x87211deead1c8fd3u},
    {0, 0x800008cb7b51c4fcu, 0x837069fdb1a3d875u, 0x000008cb7b51c4fcu, 0x837069fdb1a3d8b5u, 0x0000000000000000u, 0x0000000000000040u},
    {1, 0x800008cb7b51c4fcu, 0x837069fdb1a3d875u, 0x000008cb7b51c4fcu, 0x837069fdb1a3d8b5u, 0x80001196f6a389f9u, 0x06e0d3fb6347b12au},
    {2, 0x800008cb7b51c4fcu, 0x837069fdb1a3d875u, 0x000008cb7b51c4fcu, 0x837069fdb1a3d8b5u, 0x8000000000000000u, 0x0000000000000000u},
    {3, 0x800008cb7b51c4fcu, 0x837069fdb1a3d875u, 0x000008cb7b51c4fcu, 0x837069fdb1a3d8b5u, 0xbffeffffffffffffu, 0xfffffffffffff172u},
    {0, 0x800305f073ad5356u, 0x00000000ea940000u, 0xffe61e6306b98a18u, 0x00000000a18d0000u, 0xffe61e6306b98a18u, 0x00000000a18d0000u},
    {1, 0x800305f073ad5356u, 0x00000000ea940000u, 0xffe61e6306b98a18u, 0x00000000a18d0000u, 0x7fe61e6306b98a18u, 0x00000000a18d0000u},
    {2, 0x800305f073ad5356u, 0x00000000ea940000u, 0xffe61e6306b98a18u, 0x00000000a18d0000u, 0x3fea2507f419d9e7u, 0x235d8453d7c89395u},
    {3, 0x800305f073ad5356u, 0x00000000ea940000u, 0xffe61e6306b98a18u, 0x00000000a18d0000u, 0x0000000000000000u, 0x0000000000000000u},
    {0, 0x83f241a6a68bae2bu, 0x2f8f1d8d9b8653b7u, 0x80006291d48a0075u, 0x00000000c7c70000u, 0x83f241a6a68bae2bu, 0x2f8f1d8d9b8653b7u},
    {1, 0x83f241a6a68bae2bu, 0x2f8f1d8d9b8653b7u, 0x80006291d48a0075u, 0x00000000c7c70000u, 0x83f241a6a68bae2bu, 0x2f8f1d8d9b8653b7u},
    {2, 0x83f241a6a68bae2bu, 0x2f8f1d8d9b8653b7u, 0x80006291d48a0075u, 0x00000000c7c70000u, 0x0000000000000000u, 0x0000000000000000u},
    {3, 0x83f241a6a68bae2bu, 0x2f8f1d8d9b8653b7u, 0x80006291d48a0075u, 0x00000000c7c70000u, 0x43f1a1b009e40814u, 0xc3c814a4598afe75u},
    {0, 0x33d30000000000dfu, 0xe4522da548133ce4u, 0x5d22000000000079u, 0x54351b305d8ea637u, 0x5d22000000000079u, 0x54351b305d8ea637u},
    {1, 0x33d30000000000dfu, 0xe4522da548133ce4u, 0x5d22000000000079u, 0x54351b305d8ea637u, 0xdd22000000000079u, 0x54351b305d8ea637u},
    {2, 0x33d30000000000dfu, 0xe4522da548133ce4u, 0x5d22000000000079u, 0x54351b305d8ea637u, 0x50f6000000000159u, 0x388748d60fbe7350u},
    {3, 0x33d30000000000dfu, 0xe4522da548133ce4u, 0x5d22000000000079u, 0x54351b305d8ea637u, 0x16b0000000000066u, 0x901d1274b9e8bc5fu},
    {0, 0x3ffdff993e12acd5u, 0x00000000e4c70000u, 0x3ffdff993e12acd5u, 0x00000000e4c700ebu, 0x3ffeff993e12acd5u, 0x00000000e4c70076u},
    {1, 0x3ffdff993e12acd5u, 0x00000000e4c70000u, 0x3ffdff993e12acd5u, 0x00000000e4c700ebu, 0xbf94d60000000000u, 0x0000000000000000u},
    {2, 0x3ffdff993e12acd5u, 0x00000000e4c70000u, 0x3ffdff993e12acd5u, 0x00000000e4c700ebu, 0x3ffcff3290c4e7acu, 0xfcd6f7533dceac53u},
    {3, 0x3ffdff993e12acd5u, 0x00000000e4c70000u, 0x3ffdff993e12acd5u, 0x00000000e4c700ebu, 0x3ffeffffffffffffu, 0xffffffffffffff15u},
    {0, 0x000017711dd59773u, 0x92080269395f809du, 0x006d000000000000u, 0x0000000000000000u, 0x006d000000000000u, 0x0000000000000001u},
    {1, 0x000017711dd59773u, 0x92080269395f809du, 0x006d000000000000u, 0x0000000000000000u, 0x806cffffffffffffu, 0xfffffffffffffffdu},
    {2, 0x000017711dd59773u, 0x92080269395f809du, 0x006d000000000000u, 0x0000000000000000u, 0x0000000000000000u, 0x0000000000000000u},
    {3, 0x000017711dd59773u, 0x92080269395f809du, 0x006d000000000000u, 0x0000000000000000u, 0x3f8f7711dd597739u, 0x2080269395f809d0u},
    {0, 0x8002278b2db2f1f7u, 0x000000001ac30000u, 0x470bef942f1a5125u, 0x00000000927a0000u, 0x470bef942f1a5125u, 0x00000000927a0000u},
    {1, 0x8002278b2db2f1f7u, 0x000000001ac30000u, 0x470bef942f1a5125u, 0x00000000927a0000u, 0xc70bef942f1a5125u, 0x00000000927a0000u},
    {2, 0x8002278b2db2f1f7u, 0x000000001ac30000u, 0x470bef942f1a5125u, 0x00000000927a0000u, 0x870f1e10981a2e42u, 0x5d7c12c17e4de186u},
    {3, 0x8002278b2db2f1f7u, 0x000000001ac30000u, 0x470bef942f1a5125u, 0x00000000927a0000u, 0x8000000000000000u, 0x0000000000000000u},
};

constexpr Narrowing128 narrowing128[] = {
    {0xbbd314d4430c32b6u, 0xc366ae2c20764753u, 0x8000000000000045u, 0x80000000u},
    {0x3f780c145535098fu, 0x9e66e2665154e05cu, 0x3780c145535098fau, 0x00004305u},
    {0xc3fd4fbc1a4b3a65u, 0xb6a11497bd5f9551u, 0xffd4fbc1a4b3a65bu, 0xff800000u},
    {0xc07d32063244d097u, 0xb0ba1fab0cea9cf6u, 0xc7d32063244d097bu, 0xfe990319u},
    {0xbfca072800000000u, 0x0000000000000000u, 0xbca0728000000000u, 0xa5039400u},
    {0xbff912fb3eaf4ae0u, 0xf79edd7dd2b6ac75u, 0xbf912fb3eaf4ae0fu, 0xbc897d9fu},
    {0x3bd450c2ec0d44aau, 0x5c9a817bab5734a3u, 0x00000000000000a8u, 0x00000000u},
    {0xbf75453c5b4fe5bcu, 0x3c0f74a626599577u, 0xb75453c5b4fe5bc4u, 0x80000a2au},
    {0xc3ff5ed3fe9f0341u, 0xe542a8d784c4cd07u, 0xfff0000000000000u, 0xff800000u},
    {0xc07dccd800000000u, 0x0000000000000000u, 0xc7dccd8000000000u, 0xfee66c00u},
    {0xc03ecfbd9a6c4ff4u, 0x3fd953622763ea6bu, 0xc3ecfbd9a6c4ff44u, 0xdf67decdu},
    {0xc04cf2701340dd13u, 0x7c232e1ec8217869u, 0xc4cf2701340dd138u, 0xe679380au},
    {0xbbe921383b9eabf5u, 0xb7d7de7ceef9cbe2u, 0x80000000121383bau, 0x80000000u},
    {0x3f67c97ea0095a8du, 0x431f59d9e2be4b78u, 0x367c97ea0095a8d4u, 0x00000000u},
    {0x43fe649800000000u, 0x0000000000000000u, 0x7fe6498000000000u, 0x7f800000u},
    {0x407dae39c0908a58u, 0x00ae31f7fce03d4cu, 0x47dae39c0908a580u, 0x7ed71ce0u},
    {0xbfed0d75101428e1u, 0x6335ea6d4bc218f0u, 0xbed0d75101428e16u, 0xb686ba88u},
    {0x3ffb1b4a45632d9fu, 0x05bab26334996c04u, 0x3fb1b4a45632d9f0u, 0x3d8da523u},
    {0xbbdead643f569ebdu, 0x61d7586b88d83cc0u, 0x8000000000035ac8u, 0x80000000u},
    {0xbf813d6800000000u, 0x0000000000000000u, 0xb813d68000000000u, 0x809eb400u},
    {0x43fdb6085eaf82a4u, 0xf366bdebfce4f4a1u, 0x7fdb6085eaf82a4fu, 0x7f800000u},
    {0x407fc983279aa59cu, 0x1a1909b47c6177d7u, 0x47fc983279aa59c2u, 0x7f800000u},
    {0x3fc4d2c9d4e455feu, 0x8248764bb14d22d5u, 0x3c4d2c9d4e455fe8u, 0x226964eau},
    {0xbfce2549c826bf8eu, 0x8d33c1a4270ad171u, 0xbce2549c826bf8e9u, 0xa712a4e4u},
    {0x3bdbbdd800000000u, 0x0000000000000000u, 0x0000000000006f76u, 0x00000000u},
    {0xbf65896f137b3d22u, 0x5c1eafbbf386c3d8u, 0xb65896f137b3d226u, 0x80000000u},
    {0xc3fe7a226e6357e0u, 0x75ca2cad0a08694fu, 0xffe7a226e6357e07u, 0xff800000u},
    {0x407e85ea19910764u, 0xd1139d4b71db7c6au, 0x47e85ea19910764du, 0x7f42f50du},
    {0xc045f02b064005a1u, 0x4e26d6315b2dcdeau, 0xc45f02b064005a15u, 0xe2f81583u},
    {0xc0433e9800000000u, 0x0000000000000000u, 0xc433e98000000000u, 0xe19f4c00u},
    {0xbc00cc2956b5ae29u, 0x5f8c5c5ec2dc6f35u, 0x800e614ab5ad714bu, 0x80000000u},
    {0x3f6789a54648bbb4u, 0x4f0a4e16061a47c3u, 0x36789a54648bbb45u, 0x00000000u},
    {0xc3ff6b8a69828115u, 0xb08147518f7d6157u, 0xfff0000000000000u, 0xff800000u},
    {0xc07e1249d49b41d3u, 0xfcdcad3bcef86390u, 0xc7e1249d49b41d40u, 0xff0924eau},
    {0x3fcc22f800000000u, 0x0000000000000000u, 0x3cc22f8000000000u, 0x26117c00u},
    {0x3fef77a6be994e95u, 0xb4d46bff8ef57948u, 0x3ef77a6be994e95bu, 0x37bbd35fu},
    {0x3bf836cb545b0888u, 0x524308b98c129c99u, 0x000009b65aa2d844u, 0x00000000u},
    {0xbf72d09b40d3842au, 0x036b1f9ce17269a2u, 0xb72d09b40d3842a0u, 0x800001d1u},
    {0xc3fdc717de804a7bu, 0x3ed7167f303eb42fu, 0xffdc717de804a7b4u, 0xff800000u},
    {0x407d5a0800000000u, 0x0000000000000000u, 0x47d5a08000000000u, 0x7ead0400u},
    {0xc0346101916ff320u, 0x1f336221fe59e4c6u, 0xc346101916ff3202u, 0xda3080c9u},
    {0xbfddd6a1ab533422u, 0x518e5895efd8dacau, 0xbddd6a1ab5334225u, 0xaeeb50d6u},
    {0xbbed7f55d6dd2c5au, 0xf36f1f64eeb4c082u, 0x800000017f55d6ddu, 0x80000000u},
    {0xbf7d48d27544bc7du, 0x03524c6b03848a45u, 0xb7d48d27544bc7d0u, 0x800a4694u},
    {0xc3ffc5a800000000u, 0x0000000000000000u, 0xfff0000000000000u, 0xff800000u},
    {0xc07ec59dc5f7f56fu, 0x8be73d803fa6a145u, 0xc7ec59dc5f7f56f9u, 0xff62cee3u},
    {0xc0508295ffcb6bf8u, 0x361a16344dcf032fu, 0xc508295ffcb6bf83u, 0xe8414b00u},
    {0xbf9f7d37490b4013u, 0x4a61d3a869ed3253u, 0xb9f7d37490b40135u, 0x8fbe9ba5u},
    {0x3bcf8932ed7a3e54u, 0x8a4980ff2fb5df28u, 0x0000000000000006u, 0x00000000u},
    {0xbf80cac800000000u, 0x0000000000000000u, 0xb80cac8000000000u, 0x8072b200u},
    {0xc3fefaca999575abu, 0xa18df2376c4e5580u, 0xffefaca999575abau, 0xff800000u},
    {0xc07d22a14cedd068u, 0x710e5930ac9d11c8u, 0xc7d22a14cedd0687u, 0xfe9150a6u},
    {0xbfc3c9b757d27ea3u, 0x1685d567a70a129eu, 0xbc3c9b757d27ea31u, 0xa1e4dbacu},
    {0x4034ffeed37a9073u, 0x18950d26b1501993u, 0x434ffeed37a90732u, 0x5a7ff76au},
    {0xbbef24a800000000u, 0x0000000000000000u, 0x8000000492a00000u, 0x80000000u},
    {0x3f7b0a4df639d4c5u, 0xb0c6bd93b560362cu, 0x37b0a4df639d4c5bu, 0x0002149cu},
    {0xc3fe29b62526dc6bu, 0x0bafea650d70eb13u, 0xffe29b62526dc6b1u, 0xff800000u},
    {0x407f1668883ff3a5u, 0xf82b1e2e22a3c502u, 0x47f1668883ff3a60u, 0x7f800000u},
    {0xbfdf215af8019a92u, 0x062a152c848b7d27u, 0xbdf215af8019a920u, 0xaf90ad7cu},
    {0x3fac39d800000000u, 0x0000000000000000u, 0x3ac39d8000000000u, 0x161cec00u},
};

constexpr FromInteger128 from_integer128[] = {
    {0x00000000000b45abu, 0x043a402af9723028u, false, 0x405268b560874805u, 0x5f2e460500000000u},
    {0x0000000000000000u, 0x00000000000239f0u, true, 0x40101cf800000000u, 0x0000000000000000u},
    {0x0000000000000000u, 0xa543ffcdc22f5156u, false, 0x403e4a87ff9b845eu, 0xa2ac000000000000u},
    {0x001b240afd21757eu, 0xb709530af39aaa19u, true, 0x4073b240afd21757u, 0xeb709530af39aaa2u},
    {0x00000001ecc608fbu, 0x27cd23f29237d3b2u, false, 0x405fecc608fb27cdu, 0x23f29237d3b20000u},
    {0x0000000000000000u, 0x0000000000001d13u, true, 0x400bd13000000000u, 0x0000000000000000u},
    {0x0000027914ab17cau, 0xb55aed906578b0f3u, false, 0x40683c8a558be55au, 0xad76c832bc587980u},
    {0x03a593aabb7ce4a9u, 0x2b4a3e0089f2e22au, true, 0x4078d2c9d55dbe72u, 0x5495a51f0044f971u},
    {0x0f22f789aee4c4bdu, 0x9a735deebcbe5050u, false, 0x407ae45ef135dc98u, 0x97b34e6bbdd797cau},
    {0x000000000000007au, 0x054ee2f81ad91d95u, true, 0x4045e8153b8be06bu, 0x6476540000000000u},
    {0x000000000077a8c6u, 0xf8cbf76f4e0fdb64u, false, 0x4055dea31be32fddu, 0xbd383f6d90000000u},
    {0x000899b95088645eu, 0xbed1b5b8657cdba3u, true, 0x407213372a110c8bu, 0xd7da36b70caf9b74u},
    {0x00000000000012bbu, 0xacecffd4a0cbd988u, false, 0x404b2bbacecffd4au, 0x0cbd988000000000u},
    {0x0000000000033dbeu, 0x41597295171877d5u, true, 0x40509edf20acb94au, 0x8b8c3bea80000000u},
    {0x000000042bba7222u, 0x51e3b1b8ebe9f358u, false, 0x40610aee9c889478u, 0xec6e3afa7cd60000u},
    {0x0000000000000000u, 0x2d51ed4b2ed8b4c3u, true, 0x403c6a8f6a5976c5u, 0xa618000000000000u},
    {0x0000000000000002u, 0xb58eee6bc1a92275u, false, 0x40405ac77735e0d4u, 0x913a800000000000u},
    {0x0000000000000000u, 0x00000000516d69f2u, true, 0x401d45b5a7c80000u, 0x0000000000000000u},
    {0x0000000000000000u, 0x00005544612cf1f2u, false, 0x402d551184b3c7c8u, 0x0000000000000000u},
    {0x0000000000000000u, 0x002b4278250a1790u, true, 0x40345a13c12850bcu, 0x8000000000000000u},
    {0x0000000000000000u, 0x000000000b7072c4u, false, 0x401a6e0e58800000u, 0x0000000000000000u},
    {0x0000000000f8452cu, 0x68231731272dc619u, true, 0x4056f08a58d0462eu, 0x624e5b8c32000000u},
    {0x000000000000000eu, 0x36d7e2b6cfb6213cu, false, 0x4042c6dafc56d9f6u, 0xc427800000000000u},
    {0x0000000000000000u, 0x003dd9b9c5d3fbb5u, true, 0x4034eecdce2e9fddu, 0xa800000000000000u},
    {0x000ce3719d354044u, 0x716fe3d9f0bef6f4u, false, 0x40729c6e33a6a808u, 0x8e2dfc7b3e17dedeu},
    {0x0000000000000000u, 0x0000000000000034u, true, 0x4004a00000000000u, 0x0000000000000000u},
    {0x0000406215be9ec8u, 0x3da0d906c176ddf8u, false, 0x406d018856fa7b20u, 0xf683641b05db77e0u},
    {0x0000000000000000u, 0x01fc75e3c6e1f953u, true, 0x4037fc75e3c6e1f9u, 0x5300000000000000u},
    {0x0000000000000000u, 0x00000000000000a6u, false, 0x40064c0000000000u, 0x0000000000000000u},
    {0xa909e84d09e93538u, 0x06edd7c39db4a952u, true, 0xc07d5bd85ecbd85bu, 0x2b1fe448a0f1892du},
    {0x0000000000000000u, 0x090b22ebb00bfacau, false, 0x403a21645d76017fu, 0x5940000000000000u},
    {0x0000000000000000u, 0x000000000017d2beu, true, 0x40137d2be0000000u, 0x0000000000000000u},
    {0x0000000000000001u, 0x0a1ba76897274fbcu, false, 0x403f0a1ba7689727u, 0x4fbc000000000000u},
    {0x000000000000039cu, 0xe4d3dc0cf8ae2fd9u, true, 0x4048ce7269ee067cu, 0x5717ec8000000000u},
    {0x0000000000000000u, 0x0008e4c119d6253fu, false, 0x40321c98233ac4a7u, 0xe000000000000000u},
    {0x0000000000000000u, 0x00021c444957b400u, true, 0x40300e2224abda00u, 0x0000000000000000u},
    {0x000000000001aba2u, 0x2ee54dce2b011906u, false, 0x404faba22ee54dceu, 0x2b01190600000000u},
    {0x0000000000000000u, 0x000000000000f614u, true, 0x400eec2800000000u, 0x0000000000000000u},
    {0x0000000000000000u, 0xbc7230f88319a915u, false, 0x403e78e461f10633u, 0x522a000000000000u},
    {0x000000000001cf5cu, 0x5041f7f0a337cd1bu, true, 0x404fcf5c5041f7f0u, 0xa337cd1b00000000u},
};

constexpr ToInteger128 to_integer128[] = {
    {0x403087d152522fc3u, 0x242ef10383c3cf1du, false, 0x0000000000000000u, 0x00030fa2a4a45f86u},
    {0x405b52a387829b77u, 0xdc5e139bc9a13886u, true, 0x00000000152a3878u, 0x29b77dc5e139bc9au},
    {0x400037f4e80f7adfu, 0x504e393f30bbec86u, false, 0x0000000000000000u, 0x0000000000000002u},
    {0xc069d0aadd326b89u, 0x6a950af2c5e29767u, true, 0xfffff8bd548b3651u, 0xda55abd434e875a3u},
    {0x401d770a3cfa77eeu, 0x4cb58ee46d21f504u, false, 0x0000000000000000u, 0x000000005dc28f3eu},
    {0x400049d72699b519u, 0x5deec68b4aa5cf47u, true, 0x0000000000000000u, 0x0000000000000002u},
    {0x40329ea74bd07119u, 0xf1f82d7266947533u, false, 0x0000000000000000u, 0x000cf53a5e8388cfu},
    {0x403a9a2e21ba386eu, 0xedd8ecaa787b195cu, true, 0x0000000000000000u, 0x0cd1710dd1c3776eu},
    {0x401d3b955b7e590bu, 0xc36a85b6a2843d31u, false, 0x0000000000000000u, 0x000000004ee556dfu},
    {0xc07829416fff0105u, 0x1bd503a5936b7b33u, true, 0xfdad7d2001fdf5c8u, 0x55f8b4d929099a00u},
    {0x404622112f75aa9cu, 0x64c1035416ebf3bbu, false, 0x0000000000000091u, 0x0897bad54e326081u},
    {0x4048d14324c60301u, 0xf9afbf4d3dbf56acu, true, 0x00000000000003a2u, 0x86498c0603f35f7eu},
    {0x4046447426ae5d21u, 0x604565563dfb9c59u, false, 0x00000000000000a2u, 0x3a13572e90b022b2u},
    {0x405a46ed6e47a75au, 0x2807cf384dfb1aafu, true, 0x000000000a376b72u, 0x3d3ad1403e79c26fu},
    {0x40139893d85bed58u, 0xb0b5546dc787f8e9u, false, 0x0000000000000000u, 0x000000000019893du},
    {0xc001e83272948bd2u, 0x266a510731d176ffu, true, 0xffffffffffffffffu, 0xfffffffffffffff9u},
    {0x404495627e3fc9abu, 0x12e4e941fae16129u, false, 0x0000000000000032u, 0xac4fc7f935625c9du},
    {0xc077a37e4c1fcf74u, 0x51b5f200fa5df116u, true, 0xfe5c81b3e0308baeu, 0x4a0dff05a20eea00u},
    {0x4069b30b33e48665u, 0x41cf3c63bd100a31u, false, 0x000006cc2ccf9219u, 0x95073cf18ef44028u},
    {0xc02897ba6f3b6b7du, 0x44f93a55cb58788cu, true, 0xffffffffffffffffu, 0xfffffcd08b21892au},
    {0x406aa14cfa8c8607u, 0x03d413492b64b4eeu, false, 0x00000d0a67d46430u, 0x381ea09a495b25a7u},
    {0x404a22534e82d735u, 0x2213005683a13015u, true, 0x0000000000000912u, 0x9a7416b9a9109802u},
    {0x405a3739a4333edcu, 0x8abbca15e6bddc64u, false, 0x0000000009b9cd21u, 0x99f6e455de50af35u},
    {0x4020d430d51ace42u, 0x1e9a00431c4e0344u, true, 0x0000000000000000u, 0x00000003a861aa35u},
    {0x405de8b94da1092du, 0x26cf58add13cd288u, false, 0x000000007a2e5368u, 0x424b49b3d62b744fu},
    {0x405b21eef77b1bceu, 0x969ab655b3a9926au, false, 0x00000000121eef77u, 0xb1bce969ab655b3au},
    {0xc078179402f0dd30u, 0x13ed10944897eb66u, true, 0xfdd0d7fa1e459fd8u, 0x25ded76ed0293400u},
    {0x400981d103cccfceu, 0x35b308bfc173f2ebu, false, 0x0000000000000000u, 0x0000000000000607u},
    {0x40503fb23729f022u, 0xc99fb214c95b0b34u, true, 0x0000000000027f64u, 0x6e53e045933f6429u},
    {0x404153b880664d0cu, 0x1562de96cee20c14u, false, 0x0000000000000005u, 0x4ee201993430558bu},
    {0xc015d5f23260ba09u, 0xb4a4b6a0763ffafcu, true, 0xffffffffffffffffu, 0xffffffffff8a8374u},
    {0x403c9104dbb89624u, 0x53a1b36aa20815cfu, false, 0x0000000000000000u, 0x32209b7712c48a74u},
    {0x40076007ddc203d8u, 0x61cbfc2da2f4f7f7u, true, 0x0000000000000000u, 0x0000000000000160u},
    {0x405ea5138c1062c1u, 0x7c9b40f3e5e19efcu, false, 0x00000000d289c608u, 0x3160be4da079f2f0u},
    {0x40438a277518271du, 0xb74aa82e54411c65u, true, 0x0000000000000018u, 0xa277518271db74aau},
    {0x40123bbdbbc9ec23u, 0xf84f601033f46833u, false, 0x0000000000000000u, 0x000000000009ddedu},
    {0xc03a0babb7020548u, 0x41d7841ae939793au, true, 0xffffffffffffffffu, 0xf7a2a247efd5bdf2u},
    {0x404194ebff12e8e2u, 0xa43bd1f889f94364u, false, 0x0000000000000006u, 0x53affc4ba38a90efu},
    {0x40326e889c194edbu, 0x4fc0fcf9745c81d8u, true, 0x0000000000000000u, 0x000b7444e0ca76dau},
};

constexpr Literal128 literals128[] = {
    {"7.456397415871730163292795492070736710489845066069928141199821541301850796257040634942998753113542205635432686024476066260081768611624186693376259427168406546115875244140625e-26", 0x3fab7139110c8c00u, 0x3c4718aae1915f16u},
    {"2.926634349303202074783936597469735315369951081149213933875355938711686167706689297586134658301856005243848696284913947374496452336864504614513649537188566540635292767547070980072021484375e-6", 0x3fec88ce63fa7c5du, 0x38b2e08cab2d3224u},
    {"1.144765142775199742779964504517183702824077793471798181887998855234857224800257220035495482816297175922206528201818112e+57", 0x40bc757f3effe777u, 0xa4bc6d8b708dfabfu},
    {"3.0871218288128125692859034680955437426131439368673440851406537619897278168638670105725087987455633182503927584432844532354724783202204318424378274692907885199638473142998376070703578729748406991699460899525320201064459979534149169921875e-53", 0x3f507a7ae391e585u, 0xdef770066788d26au},
    {"3.1383572967583609185618793780538019801989120000000000000000031383572967583609185618793780538019801989120e+43", 0x408f68440826035au, 0xe85abfba2bdac27au},
    {"6.462521705286135245283537941513655644515899739316586176401064493478846294331954716462058486344355484100260683413823598929043999448419532800e+78", 0x4104be7dcd4d2fddu, 0x1a112588970940f1u},
    {"1.3308007146276681162815099682451209269436129974429545800428485479836608478394623587015090262440393058230421890321944712831229499776122901941392517279520815034837058564755846604772855645837381644014385528862476348876953125e-46", 0x3f6684fe550308a2u, 0x53b41004b5727fc6u},
    {"8.8174904252075292056816336168698336284313608278081133535913533896939279612872785820062935323682082781266788214258565615213979913476412321879746277865654133374129794588013984404701768257878448874741150742551099028787575662136077880859375e-28", 0x3fa5176ffb224ceeu, 0x9bd2a14b9e630b9eu},
    {"3.19457747396098243976868450394562457504699093391309361322782614254258219136131023131549605437542495300906608690638677217066287994384765625e+15", 0x40326b2e70f15f82u, 0xce1295c6b7fafd77u},
    {"4.351012534074643643667156995458247244114116886495664226732598794065539163159339916080246868727708860404699905666619536250625050646169622065797904148076583920323745502400925033725798130035400390625e-36", 0x3f897224a9783157u, 0xda7b5e3a3bc4e5c2u},
    {"1.4137370271292364800942423435273753534905109752600304483777117579661299968409452509889919132210826971666939727122946052072066406018910419651567466483858457292066557187126818462274968624114990234375e-10", 0x3fde36e251c16560u, 0x4a61dc1f83426ef0u},
    {"2.2736214692805075637272828242244109873239754072855696575322300082362521218408581682474964675448262568245927144303424677677181422785976515781044696793080441864192e+100", 0x414c4ca2e104b3e9u, 0x3d685e4ea333609fu},
    {"2.787743287445858164104138851889507723117125707670441564794696595130512653993782845977536422742650367691956880181741319109178903041788161952346877720388728307873176372771614002481430249600482133083730051925641646448639221489429473876953125e-54", 0x3f4d116bcafc223eu, 0x20983a12329f5ba4u},
    {"5.4378072818048937267461837411543695487868499723074520852070661649435132498859661083883401716134238434312034525702431629300291544688748612046331083071765001471747909589502570168696053461055100329337407378226534717562721182097278051388589137360440872726030647754669189453125e-43", 0x3f72840e0d9632cfu, 0xd903a9436bfae3dfu},
    {"5.3471234042352357463496777132958830494863767649373923665205480726119690845890328945320160536573409136504607644018669319088191821299527071434904180727538152495929097913748180437252539981024188461020627847813775841443600070629829233877228222837629800778813660144805908203125e-43", 0x3f727d955ec0c206u, 0xae1fcd0978a8f549u},
    {"7.2077828812748113142061002896686019417624877014577790933524843702386016341693353658786206173988823014357547030211066382512214716840402472603807607554736269003708279740061981078792785471165416311123408377170562744140625e-46", 0x3f69075acb220883u, 0x613e281b90f0ee9au},
    {"8.4132272655545535232575727390318858392613613822604745930811213097936111737579616962799390318858392613613822604745930811128965663456192044384387072e+85", 0x411c5a75e83c9c94u, 0x327b77be60dedf48u},
    {"2.3314183374491564456067769880078716576099395751953124999999976685816625508435543932230119921283423900604248046875e+26", 0x405681b36843ac63u, 0x57a25f36859a00c6u},
    {"9.6816005930967684253489869947339377373651585062057461584751585507831098655628790023475990579316665075708314049888908759901992658695730857576489114535434055142104625701904296875e-28", 0x3fa532d279bcf0dau, 0x1cb16e4804f8ae94u},
    {"3.5237806064290123872214270633553081458719931236352000000000035237806064290123872214270633553081458719931236352e+49", 0x40a381c55df6ddc6u, 0x80e56a0725681b4du},
    {"5.3681994326110865691644843674124104502875208297367530927571025617998323617134308355156325875895497124791702632469072428920700007350272e+73", 0x40f3e6207d5d9e04u, 0xddc53a27bd98729du},
    {"8.8406270176094963993772040278842410575351306455932805022572061188106371118766804709767059338493223136033033517670466076166349856141645578999971070115966169761193642318529428703044459325610660016536712646484375e-42", 0x3f768a4e1db8f821u, 0xc39e3075523bd2a8u},
    {"2.46243657698121359498973303171348972049517107641493755480357022844000443502025495265855924427571729517107641493755480356776600342745380665996292552753078599680e+98", 0x4145cd221c459ca4u, 0xcfa6afcaad3de143u},
    {"8.6797879051017184034479896583004595085692743840876523372567834120147156460240770412610798732637122559209284123476627432079081973792522575195107492618262767791748046875e+2", 0x4008b1fd4901e769u, 0x5eeed011fbad2d02u},
    {"9.048221961587713158135620764654302e-2092", 0x24dca10b8fd0a377u, 0x3ff6615e99d567e9u},
    {"0.5082104409090e-1433", 0x2d65a007404fc414u, 0xe9e8ef99868c3cb8u},
    {"5.8358947743996809409099e-4087", 0x0af8c575a553e111u, 0xff7db999596032feu},
    {"0.2934e-2624", 0x1df067f118fc5bb7u, 0x8972169486591209u},
    {"1.2589991525516153668280710485162722420657e624", 0x481829396f41bc5eu, 0x79991b0aa983fbdau},
    {"2.82368624088345515474099342279843415204e-1874", 0x27af26f36060ec9eu, 0x44a747104959f223u},
    {"2.143440415133975889557698316875836516209831572868003e-3653", 0x109911ba4b54dc8du, 0xad5c1ac143a6d854u},
    {"9.0808120133556730402e33", 0x406fbfb7f61bafbau, 0x6928cf2db2bc8000u},
    {"5.081684067e1187", 0x4f68638fbe963a31u, 0xfcc57ea1e43cfa28u},
    {"5.90077e3505", 0x6d7ce4011458e187u, 0x5f6c8ed899d6c387u},
    {"2.61548930820555748727552019626367377188205e-1287", 0x2f4d0be9d2694b62u, 0xb6684360530b89d1u},
    {"9.184457796767846960057e1829", 0x57be01028894f782u, 0x0fc5210c9fbe4203u},
    {"0xc.4536cb0a33c40340d1e898967dp-6193", 0x27d188a6d9614678u, 0x80681a3d1312cfa0u},
    {"0xe.76353145ac34c84df9ddp-10210", 0x1820cec6a628b586u, 0x9909bf3ba0000000u},
    {"0x3.3f3e24966d02591214f81c107e8b6ccp7281", 0x5c719f9f124b3681u, 0x2c890a7c0e083f46u},
    {"0xa.e470799659p1363", 0x45555c8e0f32cb20u, 0x0000000000000000u},
    {"0x6.e7a7b6ba85b36da9123p-8534", 0x1eabb9e9edaea16cu, 0xdb6a448c00000000u},
    {"0xe.cd379p-15337", 0x0419d9a6f2000000u, 0x0000000000000000u},
    {"0x3.8710c698c83152p-15583", 0x0321c388634c6418u, 0xa900000000000000u},
    {"0x9.50225255b356dfap-9341", 0x1b852a044a4ab66au, 0xdbf4000000000000u},
};

void binary128_vectors() {
  const fp::Format f = fp::binary128;
  for (const auto& v : arithmetic128) {
    const fp::Bits x{v.xlo, v.xhi}, y{v.ylo, v.yhi}, want{v.rlo, v.rhi};
    const fp::Result r = v.op == 0 ? fp::add(f, x, y) : v.op == 1 ? fp::subtract(f, x, y)
                       : v.op == 2 ? fp::multiply(f, x, y) : fp::divide(f, x, y);
    check(same(f, r.bits, want), std::format("binary128 op {} of {} and {}: got {}, want {}", v.op, hex(x), hex(y),
                                              hex(r.bits), hex(want)));
  }
  for (const auto& v : narrowing128) {
    const fp::Bits x{v.xlo, v.xhi};
    check(fp::convert(fp::binary64, f, x).bits == fp::Bits{v.binary64, 0}, std::format("{} to binary64", hex(x)));
    check(fp::convert(fp::binary32, f, x).bits == fp::Bits{v.binary32, 0}, std::format("{} to binary32", hex(x)));
  }
  for (const auto& v : from_integer128) {
    const fp::Bits r = fp::from_integer(f, {v.vlo, v.vhi}, v.is_signed).bits;
    check(r == fp::Bits{v.rlo, v.rhi}, std::format("{:016x}{:016x} to binary128: {}", v.vhi, v.vlo, hex(r)));
  }
  for (const auto& v : to_integer128) {
    const auto r = fp::to_integer(f, {v.xlo, v.xhi}, 128, v.is_signed);
    check(r == fp::Bits{v.rlo, v.rhi}, std::format("{:016x}{:016x} truncated", v.xhi, v.xlo));
  }
  for (const auto& v : literals128) {
    const fp::Bits r = literal(f, v.spelling);
    check(r == fp::Bits{v.lo, v.hi}, std::format("{}: got {}, want {:016x}{:016x}", v.spelling, hex(r), v.hi, v.lo));
  }
}

}  // namespace
