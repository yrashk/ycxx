// [bit.cast]: a binary128 long double on aarch64-linux-gnu is 16 bytes of encoding without padding
// (AAPCS64 §5.1.2), so __builtin_bit_cast converts it to and from any 16-byte trivially copyable
// object in constant evaluation (#1997). Expected encodings come from GCC 14 for aarch64-linux-gnu.
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target
struct Words {
  unsigned long long lo, hi;
};
struct Halves {
  unsigned int a, b, c, d;
};
struct Mixed {
  unsigned long long low;
  unsigned int middle;
  unsigned short bytes[2];
};

struct Bytes {
  unsigned char b[16];
};

static_assert(__builtin_bit_cast(Words, 1.0L).hi == 0x3fff000000000000 && __builtin_bit_cast(Words, 1.0L).lo == 0);
static_assert(__builtin_bit_cast(long double, Words{0, 0x3fff000000000000}) == 1.0L);
static_assert(__builtin_bit_cast(Bytes, -0.0L).b[15] == 0x80 && __builtin_bit_cast(Bytes, -0.0L).b[14] == 0);
static_assert(__builtin_bit_cast(Bytes, 0.1L).b[0] == 0x9a && __builtin_bit_cast(Bytes, 0.1L).b[14] == 0xfb);
static_assert(__builtin_bit_cast(Words, 0.1L).hi == 0x3ffb999999999999 && __builtin_bit_cast(Words, 0.1L).lo == 0x999999999999999a);
static_assert(__builtin_bit_cast(Halves, 0.1L).a == 0x9999999a && __builtin_bit_cast(Halves, 0.1L).d == 0x3ffb9999);
static_assert(__builtin_bit_cast(Mixed, -2.5L).middle == 0 && __builtin_bit_cast(Mixed, -2.5L).bytes[1] == 0xc000);
static_assert(__builtin_bit_cast(long double, Words{1, 0}) == 0x1p-16494L);
static_assert(__builtin_bit_cast(long double, Halves{0, 0, 0, 0x7fff0000}) == __builtin_infl());
static_assert(__builtin_bit_cast(long double, Mixed{0, 0, {0, 0x4000}}) == 2.0L);

// A NaN's payload and quiet bit survive the round trip.
constexpr long double signaling = __builtin_bit_cast(long double, Words{0x77, 0x7fff000000000000});
static_assert(__builtin_issignaling(signaling) && __builtin_bit_cast(Words, signaling).lo == 0x77);
static_assert(__builtin_bit_cast(Words, __builtin_nanl("0x5")).hi == 0x7fff800000000000 && __builtin_bit_cast(Words, __builtin_nanl("0x5")).lo == 5);

// Every value round-trips.
constexpr bool round_trips(long double x) { return __builtin_bit_cast(long double, __builtin_bit_cast(Words, x)) == x; }
static_assert(round_trips(1.0L / 3) && round_trips(-0x1p-16494L) && round_trips(0x1.ffffffffffffffffffffffffffffp16383L));
