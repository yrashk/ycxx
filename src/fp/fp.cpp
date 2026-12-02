// The operations of ycxx.fp, on unbounded integers. A finite value is unpacked to
// (-1)^negative × m × 2^e with an integer m, an operation computes the exact result, or enough of
// its leading bits with a sticky bit for the rest, and `round` encodes it.
module ycxx.fp;

import std;

namespace ycxx::fp {

namespace {

using Word = std::uint32_t;
using Wide = std::uint64_t;

// An unsigned integer of any size: 32-bit words, least significant first, no leading zero word.
class Natural {
public:
  Natural() = default;
  explicit Natural(u64 value) {
    for (; value; value >>= 32) words_.push_back(Word(value));
  }
  explicit Natural(Bits value) : Natural(value.hi) {
    shift_left(64);
    add(Natural(value.lo));
  }

  bool zero() const { return words_.empty(); }
  std::size_t bit_width() const {
    return words_.empty() ? 0 : 32 * (words_.size() - 1) + std::size_t(std::bit_width(words_.back()));
  }
  bool bit(std::size_t i) const { return i / 32 < words_.size() && (words_[i / 32] >> (i % 32) & 1); }
  void set_bit(std::size_t i) {
    if (i / 32 >= words_.size()) words_.resize(i / 32 + 1);
    words_[i / 32] |= Word{1} << (i % 32);
  }
  // Whether any of the bits below bit `n` is set.
  bool any_below(std::size_t n) const {
    for (std::size_t i = 0; i < words_.size() && 32 * i < n; ++i) {
      const std::size_t bits = std::min<std::size_t>(32, n - 32 * i);
      if (words_[i] & (bits == 32 ? ~Word{0} : (Word{1} << bits) - 1)) return true;
    }
    return false;
  }
  // The low 128 bits.
  Bits low() const {
    const auto word = [&](std::size_t i) { return i < words_.size() ? Wide(words_[i]) : 0; };
    return {word(0) | word(1) << 32, word(2) | word(3) << 32};
  }

  void shift_left(std::size_t count) {
    if (words_.empty() || count == 0) return;
    words_.insert(words_.begin(), count / 32, 0);
    if (const Word bits = count % 32) {
      Word carry = 0;
      for (Word& word : words_) {
        const Word next = word >> (32 - bits);
        word = word << bits | carry;
        carry = next;
      }
      if (carry) words_.push_back(carry);
    }
  }
  void shift_right(std::size_t count) {
    if (count / 32 >= words_.size()) {
      words_.clear();
      return;
    }
    words_.erase(words_.begin(), words_.begin() + std::ptrdiff_t(count / 32));
    if (const Word bits = count % 32) {
      for (std::size_t i = 0; i < words_.size(); ++i)
        words_[i] = words_[i] >> bits | (i + 1 < words_.size() ? words_[i + 1] << (32 - bits) : 0);
    }
    trim();
  }

  void add(const Natural& other) {
    if (words_.size() < other.words_.size()) words_.resize(other.words_.size());
    Wide carry = 0;
    for (std::size_t i = 0; i < words_.size(); ++i) {
      carry += Wide(words_[i]) + (i < other.words_.size() ? other.words_[i] : 0);
      words_[i] = Word(carry);
      carry >>= 32;
    }
    if (carry) words_.push_back(Word(carry));
  }
  void subtract(const Natural& other)
    pre(*this >= other)
  {
    Wide borrow = 0;
    for (std::size_t i = 0; i < words_.size(); ++i) {
      const Wide difference = Wide(words_[i]) - (i < other.words_.size() ? other.words_[i] : 0) - borrow;
      words_[i] = Word(difference);
      borrow = difference >> 63;
    }
    trim();
  }
  void multiply_add(Word factor, Word addend = 0) {
    Wide carry = addend;
    for (Word& word : words_) {
      carry += Wide(word) * factor;
      word = Word(carry);
      carry >>= 32;
    }
    if (carry) words_.push_back(Word(carry));
  }
  void multiply_by_power_of_five(std::size_t power) {
    constexpr Word five_to_thirteen = 1220703125;
    for (; power >= 13; power -= 13) multiply_add(five_to_thirteen);
    Word factor = 1;
    for (std::size_t i = 0; i < power; ++i) factor *= 5;
    multiply_add(factor);
  }
  friend Natural operator*(const Natural& a, const Natural& b) {
    Natural r;
    if (a.zero() || b.zero()) return r;
    r.words_.assign(a.words_.size() + b.words_.size(), 0);
    for (std::size_t i = 0; i < a.words_.size(); ++i) {
      Wide carry = 0;
      for (std::size_t j = 0; j < b.words_.size(); ++j) {
        carry += Wide(a.words_[i]) * b.words_[j] + r.words_[i + j];
        r.words_[i + j] = Word(carry);
        carry >>= 32;
      }
      r.words_[i + b.words_.size()] = Word(carry);
    }
    r.trim();
    return r;
  }

  std::strong_ordering operator<=>(const Natural& other) const {
    if (const auto size = words_.size() <=> other.words_.size(); size != 0) return size;
    return std::lexicographical_compare_three_way(words_.rbegin(), words_.rend(), other.words_.rbegin(),
                                                  other.words_.rend());
  }
  bool operator==(const Natural&) const = default;

private:
  void trim() {
    while (!words_.empty() && words_.back() == 0) words_.pop_back();
  }
  std::vector<Word> words_;
};

// The quotient of `numerator` by `denominator`, one bit at a time; `numerator` becomes the
// remainder.
// BOOTSTRAP: contracts: a precondition here crashes GCC 16.2 (gimple_add_tmp_var, with the
// named return value); the assertion states it instead.
Natural divide(Natural& numerator, const Natural& denominator) {
  contract_assert(!denominator.zero());
  Natural quotient;
  if (numerator < denominator) return quotient;
  std::size_t bit = numerator.bit_width() - denominator.bit_width();
  Natural divisor = denominator;
  divisor.shift_left(bit);
  for (;; --bit) {
    if (numerator >= divisor) {
      numerator.subtract(divisor);
      quotient.set_bit(bit);
    }
    if (bit == 0) break;
    divisor.shift_right(1);
  }
  return quotient;
}

// ------------------------------------------------------------------ encodings

constexpr Bits shl(Bits a, u32 k) {
  if (k == 0) return a;
  if (k >= 128) return {};
  if (k >= 64) return {0, a.lo << (k - 64)};
  return {a.lo << k, a.hi << k | a.lo >> (64 - k)};
}
constexpr Bits shr(Bits a, u32 k) {
  if (k == 0) return a;
  if (k >= 128) return {};
  if (k >= 64) return {a.hi >> (k - 64), 0};
  return {a.lo >> k | a.hi << (64 - k), a.hi >> k};
}
constexpr Bits low_bits(u32 n) { return n >= 128 ? Bits{~u64{0}, ~u64{0}} : shr({~u64{0}, ~u64{0}}, 128 - n); }
constexpr Bits operator&(Bits a, Bits b) { return {a.lo & b.lo, a.hi & b.hi}; }
constexpr Bits operator|(Bits a, Bits b) { return {a.lo | b.lo, a.hi | b.hi}; }
constexpr Bits operator^(Bits a, Bits b) { return {a.lo ^ b.lo, a.hi ^ b.hi}; }
constexpr Bits bit(u32 i) { return shl({1, 0}, i); }
constexpr bool test(Bits a, u32 i) { return (shr(a, i).lo & 1) != 0; }
constexpr bool none(Bits a) { return (a.lo | a.hi) == 0; }

// The fields of `f`'s encoding.
struct Fields {
  bool negative;
  u64 biased;
  Bits significand;  // the whole significand field, the explicit leading bit included
  Bits fraction;     // the bits below the leading bit, the quiet bit at the top
};
Fields fields(Format f, Bits x) {
  const u32 s = f.significand_bits();
  const Bits significand = x & low_bits(s);
  return {test(x, f.width() - 1), shr(x, s).lo & f.max_biased(), significand, significand & low_bits(f.precision - 1)};
}
Bits encode(Format f, bool negative, u64 biased, Bits significand) {
  return significand | shl({biased, 0}, f.significand_bits()) | (negative ? bit(f.width() - 1) : Bits{});
}
u32 quiet_bit(Format f) { return f.precision - 2; }

// A value of a format: its class and sign, and when finite its magnitude m × 2^e.
struct Unpacked {
  Class kind;
  bool negative;
  Natural m;
  i64 e = 0;
};
Unpacked unpack(Format f, Bits x) {
  const Fields v = fields(f, x);
  const Class kind = classify(f, x);
  Unpacked u{kind, v.negative, {}, 0};
  if (kind == Class::subnormal || kind == Class::normal) {
    Bits m = v.significand;
    if (!f.explicit_leading && v.biased != 0) m = m | bit(f.precision - 1);
    u.m = Natural(m);
    u.e = std::max<i64>(i64(v.biased), 1) - f.bias() - (f.precision - 1);
  }
  return u;
}

// (-1)^negative × (m + δ) × 2^e rounded to `f`, where δ is 0 or, when `sticky`, unknown in
// (0, 1). A sticky value needs m to have two bits beyond those a normal result keeps.
Result round(Format f, bool negative, Natural m, i64 e, bool sticky = false) {
  if (m.zero()) return {zero(f, negative)};
  const i64 p = f.precision;
  const i64 top = e + i64(m.bit_width()) - 1;  // the exponent of m's leading bit
  i64 lsb = std::max(top, f.min_exponent()) - (p - 1);  // the exponent of the result's last bit
  const i64 drop = lsb - e;
  contract_assert(!sticky || drop >= 2);
  bool half = false, rest = sticky;
  if (drop > 0) {
    half = m.bit(std::size_t(drop - 1));
    rest = rest || m.any_below(std::size_t(drop - 1));
    m.shift_right(std::size_t(drop));
  } else {
    m.shift_left(std::size_t(-drop));
  }
  Flags flags;
  flags.inexact = half || rest;
  flags.underflow = flags.inexact && top < f.min_exponent();
  if (half && (rest || m.bit(0))) m.add(Natural(1));
  if (i64(m.bit_width()) > p) {  // rounded up to the next power of two
    m.shift_right(1);
    ++lsb;
  }
  if (i64(m.bit_width()) < p) return {encode(f, negative, 0, m.low()), flags};  // subnormal
  const i64 biased = lsb + (p - 1) + f.bias();
  if (biased >= i64(f.max_biased())) {
    flags.overflow = flags.inexact = true;
    return {infinity(f, negative), flags};
  }
  const Bits significand = f.explicit_leading ? m.low() : m.low() & low_bits(u32(p - 1));
  return {encode(f, negative, u64(biased), significand), flags};
}

Bits default_nan(Format f) { return quiet_nan(f, 0); }

// IEEE 754 §6.2.3: a NaN operand propagates, quieted.
Bits quieted(Format f, Bits x) {
  const Fields v = fields(f, x);
  Bits fraction = v.fraction | bit(quiet_bit(f));
  if (f.explicit_leading) fraction = fraction | bit(f.precision - 1);
  return encode(f, v.negative, f.max_biased(), fraction);
}
std::optional<Result> propagate(Format f, Bits x, Class cx, Bits y, Class cy) {
  if (!is_nan(cx) && !is_nan(cy)) return std::nullopt;
  Flags flags;
  flags.invalid = cx == Class::signaling_nan || cy == Class::signaling_nan;
  if (cx == Class::signaling_nan) return Result{quieted(f, x), flags};
  if (cy == Class::signaling_nan) return Result{quieted(f, y), flags};
  return Result{is_nan(cx) ? x : y, flags};
}
Result invalid(Format f) { return {default_nan(f), {.invalid = true}}; }

Result sum(Format f, Bits x, Bits y, bool negate_y) {
  if (auto r = propagate(f, x, classify(f, x), y, classify(f, y))) return *r;
  Unpacked a = unpack(f, x), b = unpack(f, y);
  b.negative = b.negative != negate_y;
  if (a.kind == Class::infinity || b.kind == Class::infinity) {
    if (a.kind == b.kind && a.negative != b.negative) return invalid(f);
    return {infinity(f, a.kind == Class::infinity ? a.negative : b.negative)};
  }
  // An exact zero sum is +0, or -0 when both operands are negative (IEEE 754 §6.3).
  if (a.kind == Class::zero && b.kind == Class::zero) return {zero(f, a.negative && b.negative)};
  if (a.kind == Class::zero) return round(f, b.negative, std::move(b.m), b.e);
  if (b.kind == Class::zero) return round(f, a.negative, std::move(a.m), a.e);
  const i64 e = std::min(a.e, b.e);
  a.m.shift_left(std::size_t(a.e - e));
  b.m.shift_left(std::size_t(b.e - e));
  if (a.negative == b.negative) {
    a.m.add(b.m);
    return round(f, a.negative, std::move(a.m), e);
  }
  if (a.m == b.m) return {zero(f, false)};
  if (a.m < b.m) std::swap(a, b);
  a.m.subtract(b.m);
  return round(f, a.negative, std::move(a.m), e);
}

}  // namespace

// ------------------------------------------------------------------ classification

Class classify(Format f, Bits x) {
  const Fields v = fields(f, x);
  const bool leading = f.explicit_leading ? test(v.significand, f.precision - 1) : v.biased != 0;
  if (v.biased == f.max_biased()) {
    if (f.explicit_leading && !leading) return Class::signaling_nan;  // pseudo-infinity or pseudo-NaN
    if (none(v.fraction)) return Class::infinity;
    return test(v.fraction, quiet_bit(f)) ? Class::quiet_nan : Class::signaling_nan;
  }
  if (v.biased != 0 && !leading) return Class::signaling_nan;  // an x87 unnormal
  if (v.biased == 0 && none(v.significand)) return Class::zero;
  return leading ? Class::normal : Class::subnormal;
}

bool sign(Format f, Bits x) { return test(x, f.width() - 1); }
Bits negate(Format f, Bits x) { return x ^ bit(f.width() - 1); }
Bits abs(Format f, Bits x) { return x & low_bits(f.width() - 1); }
Bits zero(Format f, bool negative) { return encode(f, negative, 0, {}); }
Bits infinity(Format f, bool negative) {
  return encode(f, negative, f.max_biased(), f.explicit_leading ? bit(f.precision - 1) : Bits{});
}
Bits quiet(Format f, Bits x) { return quieted(f, x); }
Bits quiet_nan(Format f, u64 payload) { return quieted(f, encode(f, false, f.max_biased(), Bits{payload, 0} & low_bits(quiet_bit(f)))); }
Bits signaling_nan(Format f, u64 payload) {
  Bits fraction = Bits{payload, 0} & low_bits(quiet_bit(f));
  if (none(fraction)) fraction = bit(quiet_bit(f) - 1);
  if (f.explicit_leading) fraction = fraction | bit(f.precision - 1);
  return encode(f, false, f.max_biased(), fraction);
}

std::partial_ordering compare(Format f, Bits x, Bits y) {
  const Class cx = classify(f, x), cy = classify(f, y);
  if (is_nan(cx) || is_nan(cy)) return std::partial_ordering::unordered;
  if (cx == Class::zero && cy == Class::zero) return std::partial_ordering::equivalent;
  const Fields a = fields(f, x), b = fields(f, y);
  if (a.negative != b.negative) return a.negative ? std::partial_ordering::less : std::partial_ordering::greater;
  // The magnitude's order: a subnormal's exponent field 0 scales as 1 does, and its significand
  // lacks the leading bit.
  const auto magnitude = [&](const Fields& v) {
    const Bits m = f.explicit_leading || v.biased == 0 ? v.significand : v.significand | bit(f.precision - 1);
    return std::tuple(std::max<u64>(v.biased, 1), m.hi, m.lo);
  };
  const auto order = magnitude(a) <=> magnitude(b);
  return a.negative ? 0 <=> order : order <=> 0;
}

// ------------------------------------------------------------------ arithmetic

Result add(Format f, Bits x, Bits y) { return sum(f, x, y, false); }
Result subtract(Format f, Bits x, Bits y) { return sum(f, x, y, true); }

Result multiply(Format f, Bits x, Bits y) {
  const Class cx = classify(f, x), cy = classify(f, y);
  if (auto r = propagate(f, x, cx, y, cy)) return *r;
  const bool negative = sign(f, x) != sign(f, y);
  if (cx == Class::infinity || cy == Class::infinity) {
    if (cx == Class::zero || cy == Class::zero) return invalid(f);
    return {infinity(f, negative)};
  }
  if (cx == Class::zero || cy == Class::zero) return {zero(f, negative)};
  const Unpacked a = unpack(f, x), b = unpack(f, y);
  return round(f, negative, a.m * b.m, a.e + b.e);
}

Result divide(Format f, Bits x, Bits y) {
  const Class cx = classify(f, x), cy = classify(f, y);
  if (auto r = propagate(f, x, cx, y, cy)) return *r;
  const bool negative = sign(f, x) != sign(f, y);
  if (cx == Class::infinity) {
    if (cy == Class::infinity) return invalid(f);
    return {infinity(f, negative)};
  }
  if (cy == Class::infinity) return {zero(f, negative)};
  if (cy == Class::zero) {
    if (cx == Class::zero) return invalid(f);
    return {infinity(f, negative), {.divide_by_zero = true}};
  }
  if (cx == Class::zero) return {zero(f, negative)};
  Unpacked a = unpack(f, x);
  const Unpacked b = unpack(f, y);
  // Enough quotient bits for `round`: precision + 2 at least.
  const i64 shift = std::max<i64>(0, f.precision + 2 + i64(b.m.bit_width()) - i64(a.m.bit_width()));
  a.m.shift_left(std::size_t(shift));
  Natural quotient = divide(a.m, b.m);
  return round(f, negative, std::move(quotient), a.e - b.e - shift, !a.m.zero());
}

// ------------------------------------------------------------------ conversions

Result convert(Format to, Format from, Bits x) {
  const Class c = classify(from, x);
  const bool negative = sign(from, x);
  switch (c) {
    case Class::quiet_nan:
    case Class::signaling_nan: {
      const Bits fraction = fields(from, x).fraction;
      const i64 shift = i64(to.precision) - i64(from.precision);
      const Bits aligned = shift >= 0 ? shl(fraction, u32(shift)) : shr(fraction, u32(-shift));
      const Bits nan = quieted(to, encode(to, false, to.max_biased(), aligned & low_bits(to.precision - 1)));
      return {negative ? negate(to, nan) : nan, {.invalid = c == Class::signaling_nan}};
    }
    case Class::infinity: return {infinity(to, negative)};
    case Class::zero: return {zero(to, negative)};
    case Class::subnormal:
    case Class::normal: {
      Unpacked u = unpack(from, x);
      return round(to, negative, std::move(u.m), u.e);
    }
  }
  std::unreachable();
}

Result from_integer(Format f, Bits value, bool is_signed) {
  const bool negative = is_signed && test(value, 127);
  if (negative) {
    value = Bits{~value.lo, ~value.hi};
    value.lo += 1;
    if (value.lo == 0) value.hi += 1;
  }
  return round(f, negative, Natural(value), 0);
}

std::optional<Bits> to_integer(Format f, Bits x, u32 width, bool is_signed) {
  const Class c = classify(f, x);
  if (!is_finite(c)) return std::nullopt;
  if (c == Class::zero) return Bits{};
  Unpacked u = unpack(f, x);
  if (u.e >= 0) {
    if (i64(u.m.bit_width()) + u.e > 128) return std::nullopt;
    u.m.shift_left(std::size_t(u.e));
  } else {
    u.m.shift_right(std::size_t(-u.e));
  }
  if (u.m.zero()) return Bits{};
  // The magnitudes the type holds: below 2^width, or 2^(width - 1) and one more when negative.
  const std::size_t limit = is_signed ? width - 1 : width;
  const bool fits = u.m.bit_width() <= limit || (is_signed && u.negative && u.m.bit_width() == limit + 1 &&
                                                 !u.m.any_below(limit));
  if (!fits || (!is_signed && u.negative)) return std::nullopt;
  Bits r = u.m.low();
  if (u.negative) {
    r = Bits{~r.lo, ~r.hi};
    r.lo += 1;
    if (r.lo == 0) r.hi += 1;
  }
  return r;
}

// ------------------------------------------------------------------ literals

namespace {

// The value of the exponent part, clamped far beyond any format's range.
i64 literal_exponent(std::string_view spelling) {
  const bool negative = spelling.starts_with('-');
  if (negative || spelling.starts_with('+')) spelling.remove_prefix(1);
  constexpr i64 limit = i64{1} << 40;
  i64 value = 0;
  for (char digit : spelling) {
    value = value * 10 + digit - '0';
    if (value > limit) return negative ? -limit : limit;
  }
  return negative ? -value : value;
}

}  // namespace

Bits literal(Format f, std::string_view integer, std::string_view fraction, std::string_view exponent, bool hexadecimal) {
  const i64 digit_scale = hexadecimal ? 4 : 1;
  const std::string digits = std::string(integer) + std::string(fraction);
  const auto first = digits.find_first_not_of('0');
  if (first == digits.npos) return zero(f, false);
  const auto last = digits.find_last_not_of('0');
  std::string_view significant = std::string_view(digits).substr(first, last - first + 1);
  // The value is the significant digits as an integer, times 10^scale, or 2^scale when hexadecimal.
  i64 scale = literal_exponent(exponent) +
              digit_scale * (i64(digits.size() - last - 1) - i64(fraction.size()));
  // The leading digit's position: the value is in [10^magnitude, 10^(magnitude + 1)), or in
  // [2^magnitude, 2^(magnitude + 4)). Far outside the format's range, it is an infinity or, below
  // half the least subnormal number 2^(min_exponent - precision), zero; these bounds keep a
  // margin from the exact ones.
  const i64 magnitude = scale + digit_scale * i64(significant.size() - 1);
  const i64 half_least = f.min_exponent() - i64(f.precision);
  const double log10_2 = std::log10(2.0);
  if (hexadecimal ? magnitude > f.max_exponent() : magnitude > i64(std::ceil(double(f.max_exponent() + 1) * log10_2)) + 1)
    return infinity(f, false);
  if (hexadecimal ? magnitude + 4 <= half_least : magnitude + 2 < i64(std::floor(double(half_least) * log10_2)))
    return zero(f, false);

  // A rounding midpoint is an odd multiple of 2^k with fewer than precision + 2 significant bits,
  // and k >= half_least. In hexadecimal it has at most precision / 4 + 2 significant digits; in
  // decimal, an integer has at most (max_exponent + 1) log10 2 + 1, and a fraction's digits are
  // those of the odd number times 5^-k. Digits beyond those bounds can only move an exact
  // midpoint upwards, so they are dropped and noted as a sticky bit.
  const double midpoint_digits =
      hexadecimal ? double(f.precision / 4 + 2)
                  : std::max(double(f.max_exponent() + 1) * log10_2,
                             double(-half_least) * std::log10(5.0) + double(f.precision + 2) * log10_2) + 1;
  const std::size_t retained = std::size_t(midpoint_digits) + 2;
  const bool discarded = significant.size() > retained;
  if (discarded) {
    scale += digit_scale * i64(significant.size() - retained);
    significant = significant.substr(0, retained);
  }
  Natural numerator, denominator(1);
  for (char digit : significant) {
    const Word n = digit <= '9' ? Word(digit - '0') : Word(10 + ((digit | 0x20) - 'a'));
    numerator.multiply_add(hexadecimal ? 16 : 10, n);
  }
  // 10^scale is 5^scale × 2^scale.
  if (!hexadecimal && scale > 0) numerator.multiply_by_power_of_five(std::size_t(scale));
  if (!hexadecimal && scale < 0) denominator.multiply_by_power_of_five(std::size_t(-scale));
  // Scale the quotient to precision + 2 or + 3 bits; the remainder is sticky.
  const i64 shift = i64(f.precision) + 2 + i64(denominator.bit_width()) - i64(numerator.bit_width());
  if (shift >= 0) numerator.shift_left(std::size_t(shift));
  else denominator.shift_left(std::size_t(-shift));
  Natural quotient = divide(numerator, denominator);
  return round(f, false, std::move(quotient), scale - shift, discarded || !numerator.zero()).bits;
}

}  // namespace ycxx::fp
