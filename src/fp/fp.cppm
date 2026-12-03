// Floating-point values in software (#1997): what the front end computes for a format the host
// has no type for, IEEE binary128 and x87 extended among them. Each operation is IEEE 754-2019's,
// rounded to nearest with ties to even, the only rounding [expr.const] constant evaluation sees.
// Signed zeros, subnormals, infinities and NaNs are exact; a NaN keeps its payload.
//
// One algorithm serves every format: a value is unpacked to an exact (sign, integer significand,
// power of two), computed on exactly with unbounded integers, and rounded once
// ([lex.fcon], [conv.double], [conv.fpint], [expr.add], [expr.mul]).
export module ycxx.fp;

import std;

export namespace ycxx::fp {

using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i64 = std::int64_t;

// An encoding, read as an unsigned integer of 128 bits whose low half is `lo`. A narrower format's
// encoding is in the low bits, and the bits above it are zero.
struct Bits {
  u64 lo = 0;
  u64 hi = 0;
  constexpr bool operator==(const Bits&) const = default;
};

// A binary format: the sign, a biased exponent and the significand, most significant first. An
// all-ones exponent encodes the infinities and NaNs, a zero one the zeros and subnormals.
struct Format {
  u32 precision;          // significand bits, the leading one included
  u32 exponent_bits;
  bool explicit_leading;  // the leading significand bit is stored (x87), not implied by the exponent
  constexpr bool operator==(const Format&) const = default;

  // The significand field: the bits below the exponent.
  constexpr u32 significand_bits() const { return explicit_leading ? precision : precision - 1; }
  constexpr u32 width() const { return 1 + exponent_bits + significand_bits(); }
  constexpr u64 max_biased() const { return (u64{1} << exponent_bits) - 1; }
  constexpr i64 bias() const { return (i64{1} << (exponent_bits - 1)) - 1; }
  // The exponents of the leading significand bit of the least and the greatest normal numbers.
  constexpr i64 min_exponent() const { return 1 - bias(); }
  constexpr i64 max_exponent() const { return bias(); }
};

inline constexpr Format binary32{24, 8, false};
inline constexpr Format binary64{53, 11, false};
// x86-64 System V's `long double`: an explicit integer bit, in 80 of its 128 bits.
inline constexpr Format x87_extended{64, 15, true};
// AAPCS64's `long double` (aarch64-linux-gnu).
inline constexpr Format binary128{113, 15, false};

// IEEE 754 §5.7.2's classes, without the sign. An x87 encoding whose integer bit disagrees with
// its exponent (a pseudo-NaN, pseudo-infinity or unnormal) is a signaling NaN: x87 arithmetic
// rejects it as an invalid operand, and GCC's `__builtin_issignaling` reports it. A pseudo-denormal
// (exponent zero, integer bit set) is normal: its value is at least the least normal number's.
enum class Class : std::uint8_t { zero, subnormal, normal, infinity, quiet_nan, signaling_nan };
constexpr bool is_nan(Class c) { return c == Class::quiet_nan || c == Class::signaling_nan; }
constexpr bool is_finite(Class c) { return c == Class::zero || c == Class::subnormal || c == Class::normal; }

// The exceptions of IEEE 754 §7 an operation signals.
struct Flags {
  bool invalid = false;
  bool divide_by_zero = false;
  bool overflow = false;
  bool underflow = false;
  bool inexact = false;
  constexpr bool operator==(const Flags&) const = default;
};
struct Result {
  Bits bits;
  Flags flags{};
};

Class classify(Format f, Bits x);
bool sign(Format f, Bits x);

// Sign-bit operations, which never signal and keep a NaN's payload (IEEE 754 §5.5.1).
Bits negate(Format f, Bits x);
Bits abs(Format f, Bits x);

Bits zero(Format f, bool negative);
Bits infinity(Format f, bool negative);
// A positive NaN whose significand below the quiet bit holds the low bits of `payload`, those
// that fit: GCC's `__builtin_nan*` and `__builtin_nans*`. A signaling NaN needs a nonzero payload,
// so a payload of 0 there sets the bit below the quiet bit.
Bits quiet_nan(Format f, Bits payload);
Bits signaling_nan(Format f, Bits payload);
// NaN `x` with its quiet bit set, its sign and payload kept.
Bits quiet(Format f, Bits x);

// IEEE 754 §5.11: unordered when either operand is a NaN; the zeros are equal.
std::partial_ordering compare(Format f, Bits x, Bits y);

// IEEE 754 §5.4.1. A NaN operand propagates quieted, a signaling one first, else the first
// (§6.2.3); an invalid operation gives the positive quiet NaN with payload 0.
Result add(Format f, Bits x, Bits y);
Result subtract(Format f, Bits x, Bits y);
Result multiply(Format f, Bits x, Bits y);
Result divide(Format f, Bits x, Bits y);

// IEEE 754 §5.4.2: `x` of format `from` rounded to format `to`. A NaN is quieted, with its payload
// aligned to the top of the significand, truncated when `to` is narrower.
Result convert(Format to, Format from, Bits x);
// The integer `value`, two's complement in 128 bits, rounded to `f`.
Result from_integer(Format f, Bits value, bool is_signed);
// `x` truncated toward zero ([conv.fpint]/1), as two's complement in 128 bits; none when that
// is not a value of the integer type of `width` bits (at most 128) and that signedness.
std::optional<Bits> to_integer(Format f, Bits x, u32 width, bool is_signed)
  pre(width >= 1 && width <= 128);

// [lex.fcon]/3: the value of a floating literal's digits rounded to `f`, exactly; an infinity when
// beyond the finite range, which the caller diagnoses. `integer` and `fraction` are the digits
// around the radix point, without separators; `exponent` is the exponent part's optional sign
// and decimal digits (empty for none), a power of 10, or of 2 when `hexadecimal`.
Bits literal(Format f, std::string_view integer, std::string_view fraction, std::string_view exponent, bool hexadecimal);

}  // namespace ycxx::fp
