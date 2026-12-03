// #1911, [bit.cast]: an x86-64 Linux long double is its 80-bit x87 encoding, then 6 bytes of
// padding. The encodings match GCC 16's. A padding bit of the result is indeterminate, which
// leaves an `unsigned char` without a value; a padding bit of the source is never read.
// FLAGS: --target=x86_64-pc-linux-gnu
// XFAIL: gcc GCC selects its target without --target, and gives padding bytes the value zero
struct Raw { unsigned long long lo; unsigned short hi; unsigned char pad[6]; };
struct Bytes { unsigned char b[16]; };

constexpr bool encodes(long double x, unsigned long long lo, unsigned short hi) {
  const Raw r = __builtin_bit_cast(Raw, x);
  return r.lo == lo && r.hi == hi;
}
static_assert(encodes(1.0L, 0x8000000000000000ULL, 0x3fff));
static_assert(encodes(-2.5L, 0xa000000000000000ULL, 0xc000));
static_assert(encodes(-0.0L, 0, 0x8000));
static_assert(encodes(0.1L, 0xcccccccccccccccdULL, 0x3ffb));
static_assert(encodes(0x1p-16445L, 1, 0));
static_assert(encodes(0x1p-16382L, 0x8000000000000000ULL, 0x0001));
static_assert(encodes(0x1.fffffffffffffffep16383L, 0xffffffffffffffffULL, 0x7ffe));
static_assert(encodes(__builtin_infl(), 0x8000000000000000ULL, 0x7fff));
static_assert(encodes(-__builtin_infl(), 0x8000000000000000ULL, 0xffff));
static_assert(encodes(__builtin_nanl(""), 0xc000000000000000ULL, 0x7fff));

// libycxx's <charconv> reads the 10 encoding bytes of an `unsigned char` array.
constexpr unsigned long long low_bytes(long double x) {
  const Bytes in = __builtin_bit_cast(Bytes, x);
  unsigned long long r = 0;
  for (int i = 0; i < 8; ++i) r |= static_cast<unsigned long long>(in.b[i]) << (8 * i);
  return r ^ in.b[8] ^ (static_cast<unsigned long long>(in.b[9]) << 8);
}
static_assert(low_bytes(3.0L) == (0xc000000000000000ULL ^ 0x4000));

// The other direction ignores the source's padding, even where it has no value.
constexpr long double from_bytes(unsigned long long lo, unsigned short hi) {
  Bytes out;
  for (int i = 0; i < 8; ++i) out.b[i] = static_cast<unsigned char>(lo >> (8 * i));
  out.b[8] = static_cast<unsigned char>(hi);
  out.b[9] = static_cast<unsigned char>(hi >> 8);
  return __builtin_bit_cast(long double, out);
}
static_assert(from_bytes(0x8000000000000000ULL, 0x3fff) == 1.0L);
static_assert(from_bytes(0xc000000000000000ULL, 0xc000) == -3.0L);
constexpr long double from_raw = __builtin_bit_cast(long double, Raw{0xa000000000000000ULL, 0x4000, {}});
static_assert(from_raw == 2.5L);
constexpr long double round_trip(long double x) { return __builtin_bit_cast(long double, __builtin_bit_cast(Bytes, x)); }
static_assert(round_trip(0.1L) == 0.1L && round_trip(-0x1p-16445L) == -0x1p-16445L);
