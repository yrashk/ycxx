// The native side of provider.cpp: checks each ycxx result against the same operation compiled
// natively, bit for bit, and provides the functions the provider calls back.
#include <cstdint>
#include <cstdio>
#include <cstring>

long double ld_add(long double, long double);
long double ld_sub(long double, long double);
long double ld_mul(long double, long double);
long double ld_div(long double, long double);
long double ld_neg(long double);
long double ld_fabs(long double);
long double ld_compound(long double);
bool ld_eq(long double, long double);
bool ld_ne(long double, long double);
bool ld_lt(long double, long double);
bool ld_le(long double, long double);
bool ld_gt(long double, long double);
bool ld_ge(long double, long double);
bool ld_truth(long double);
float ld_to_float(long double);
double ld_to_double(long double);
long double ld_from_float(float);
long double ld_from_double(double);
int ld_to_int(long double);
unsigned ld_to_unsigned(long double);
long long ld_to_long_long(long double);
unsigned long long ld_to_unsigned_long_long(long double);
__int128 ld_to_int128(long double);
long double ld_from_short(short);
long double ld_from_int(int);
long double ld_from_unsigned(unsigned);
long double ld_from_long_long(long long);
long double ld_from_unsigned_long_long(unsigned long long);
long double ld_from_unsigned_int128(unsigned __int128);
int ld_isnan(long double);
int ld_signbit(long double);
int ld_issignaling(long double);
long double ld_constant();
long double ld_infinity();
long double ld_nan();
extern long double ld_global;
long double ld_read_global();
void ld_store(long double*, long double);
long double ld_sum(const long double*, int);
long double ld_select(bool, long double, long double);
long double ld_max(long double, long double);
struct Holder {
  int tag;
  long double value;
};
long double ld_member(const Holder&);
long double ld_mix(int, long double, double, long double, float, long long);
long double ld_spill(long double, int, int, int, int, int, int, long double, double);
long double ld_calls_native(long double);
long double ld_discards(long double);
long double (*ld_pointer())(long double, long double);
long double ld_through_pointer(long double (*)(long double, int), long double);
struct LdOne { long double x; };
struct LdArray { long double x[1]; };
struct LdEmpty {};
struct LdBase : LdEmpty { long double x; };
union LdUnion { long double x; };
union LdWords { long double x; unsigned long long w[2]; };
union LdInt { long double x; int i; };
struct LdTagged { int tag; long double x; };
LdOne ld_one(LdOne, long double);
LdArray ld_array(LdArray);
LdBase ld_base(int, LdBase);
LdUnion ld_union(LdUnion);
LdWords ld_words(LdWords);
LdInt ld_int(LdInt);
LdTagged ld_tagged(LdTagged, LdOne);
long double ld_records(LdOne, LdOne, LdOne, LdOne, LdOne, LdOne, LdOne, int, long double, double);
long double ld_records_native(long double);

long double native_scale(long double x, int k) { return x * k; }
long double native_mix(int a, long double b, double c, long double d, float e, long long f) {
  return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000;
}
long double native_spill(long double a, int b, int c, int d, int e, int f, int g, long double h, double i) {
  return a + b + c + d + e + f + g + h * 2 + i;
}
LdOne native_one(LdOne a, int k, LdOne b) { return {a.x * k + b.x}; }
LdWords native_words(LdWords a) {
  LdWords r;
  r.x = a.x * 4;
  return r;
}

namespace {

int failures = 0;

// The 10 bytes of the encoding.
bool same(long double a, long double b) { return std::memcmp(&a, &b, 10) == 0; }

long double make(std::uint64_t significand, std::uint16_t sign_exponent) {
  unsigned char bytes[sizeof(long double)] = {};
  std::memcpy(bytes, &significand, 8);
  std::memcpy(bytes + 8, &sign_exponent, 2);
  long double x;
  std::memcpy(&x, bytes, sizeof x);
  return x;
}

void check(bool ok, const char* what, int line) {
  if (!ok) {
    std::printf("line %d: %s\n", line, what);
    ++failures;
  }
}
#define CHECK(e) check((e), #e, __LINE__)

}  // namespace

int main() {
  volatile long double third_v = 1.0L / 3, big_v = 0x1.fffffffffffffffep16383L, tiny_v = 0x1p-16445L;
  const long double third = third_v, big = big_v, tiny = tiny_v;
  const long double values[] = {0.0L, -0.0L, 1.0L, -2.5L, third, -third, big, tiny, -tiny,
                                0x1.0000000000000002p0L, 1e300L * 1e300L, 0x1.fffffffffffffffep63L};

  for (long double a : values)
    for (long double b : values) {
      CHECK(same(ld_add(a, b), a + b));
      CHECK(same(ld_sub(a, b), a - b));
      CHECK(same(ld_mul(a, b), a * b));
      if (b != 0) CHECK(same(ld_div(a, b), a / b));
      CHECK(ld_eq(a, b) == (a == b));
      CHECK(ld_ne(a, b) == (a != b));
      CHECK(ld_lt(a, b) == (a < b));
      CHECK(ld_le(a, b) == (a <= b));
      CHECK(ld_gt(a, b) == (a > b));
      CHECK(ld_ge(a, b) == (a >= b));
      CHECK(same(ld_max(a, b), a < b ? b : a));
    }
  for (long double a : values) {
    CHECK(same(ld_neg(a), -a));
    CHECK(same(ld_fabs(a), __builtin_fabsl(a)));
    CHECK(same(ld_compound(a), (a * 3 - 0.5L) + 1));
    CHECK(ld_truth(a) == bool(a));
    volatile float f = a;
    volatile double d = a;
    CHECK(ld_to_float(a) == f && __builtin_signbit(ld_to_float(a)) == __builtin_signbit(f));
    CHECK(ld_to_double(a) == d && __builtin_signbit(ld_to_double(a)) == __builtin_signbit(d));
    CHECK(same(ld_from_float(f), f));
    CHECK(same(ld_from_double(d), d));
    CHECK(ld_isnan(a) == 0);
    CHECK(ld_signbit(a) == (__builtin_signbit(a) != 0));
    CHECK(ld_issignaling(a) == 0);
  }

  // Rounding to binary32 and binary64, ties to even, and overflow.
  const long double rounding[] = {0x1.000000000000080p0L, 0x1.000000000000180p0L, 0x1.0000010p0L, 0x1.0000030p0L,
                                  0x1p-1074L * 1.5L, 0x1p-149L * 2.5L, 0x1p1024L, -0x1p128L, 0x1.fffffffffffff8p1023L};
  for (long double a : rounding) {
    volatile float f = a;
    volatile double d = a;
    CHECK(ld_to_float(a) == f);
    CHECK(ld_to_double(a) == d);
  }

  // Conversions to and from integers truncate and are exact.
  const long double integral[] = {0.0L, 0.75L, -0.75L, 7.9L, -7.9L, 2147483647.5L, -2147483648.0L, 4294967295.0L,
                                  0x1p62L, -0x1p63L, 0x1.fffffffffffffffep62L};
  for (long double a : integral) {
    if (a > -2147483649.0L && a < 2147483648.0L) CHECK(ld_to_int(a) == int(a));
    if (a > -1 && a < 4294967296.0L) CHECK(ld_to_unsigned(a) == unsigned(a));
    CHECK(ld_to_long_long(a) == (long long)a);
    if (a > -1) CHECK(ld_to_unsigned_long_long(a) == (unsigned long long)a);
    CHECK(ld_to_int128(a) == (__int128)a);
  }
  const long double high[] = {0x1p63L, 0x1.8p63L, 0x1.fffffffffffffffep63L, 0x1.00000002p63L};
  for (long double a : high) CHECK(ld_to_unsigned_long_long(a) == (unsigned long long)a);
  const long long ints[] = {0, 1, -1, 32767, -32768, 2147483647, -2147483647 - 1, 0x7fffffffffffffffLL,
                            -0x7fffffffffffffffLL - 1, 123456789012345LL};
  for (long long i : ints) {
    CHECK(same(ld_from_long_long(i), (long double)i));
    CHECK(same(ld_from_unsigned_long_long((unsigned long long)i), (long double)(unsigned long long)i));
    CHECK(same(ld_from_int(int(i)), (long double)int(i)));
    CHECK(same(ld_from_unsigned(unsigned(i)), (long double)unsigned(i)));
    CHECK(same(ld_from_short(short(i)), (long double)short(i)));
  }
  const unsigned __int128 wide = ((unsigned __int128)0xfedcba9876543210ULL << 64) | 0x0123456789abcdefULL;
  CHECK(same(ld_from_unsigned_int128(wide), (long double)wide));

  // Classification of each kind of encoding, as GCC classifies them.
  const long double encodings[] = {
      make(0xc000000000000000ULL, 0x7fff), make(0xa000000000000000ULL, 0x7fff), make(0x8000000000000000ULL, 0x7fff),
      make(0, 0x7fff), make(0x4000000000000000ULL, 0x7fff), make(0x2000000000000000ULL, 0x7fff),
      make(0x4000000000000000ULL, 0x3fff), make(0xc000000000000001ULL, 0xffff), make(0, 0x8000),
      make(0x8000000000000000ULL, 0), make(1, 0), make(0x8000000000000000ULL, 0xbfff)};
  for (long double a : encodings) {
    CHECK(ld_isnan(a) == __builtin_isnan(a));
    CHECK(ld_signbit(a) == (__builtin_signbit(a) != 0));
    CHECK(ld_issignaling(a) == __builtin_issignaling(a));
  }

  CHECK(same(ld_constant(), 0.1L));
  CHECK(same(ld_infinity(), __builtin_infl()));
  CHECK(same(ld_nan(), __builtin_nanl("0x15")));
  CHECK(same(ld_global, -1.25e-4000L));
  CHECK(same(ld_read_global(), -1.25e-4000L));
  ld_global = third;
  CHECK(same(ld_read_global(), third));

  long double array[5] = {1, 2, 3, 4, 5};
  ld_store(&array[2], third);
  CHECK(same(array[2], third) && array[1] == 2 && array[3] == 4);
  CHECK(same(ld_sum(array, 5), ((((0.0L + 1) + 2) + third) + 4) + 5));
  CHECK(same(ld_select(true, third, big), third));
  CHECK(same(ld_select(false, third, big), big));
  CHECK(same(ld_member(Holder{3, third}), third * 3));

  CHECK(same(ld_mix(1, third, 2.0, -third, 3.0f, 4), native_mix(1, third, 2.0, -third, 3.0f, 4)));
  CHECK(same(ld_spill(third, 1, 2, 3, 4, 5, 6, big / 4, 7.0), native_spill(third, 1, 2, 3, 4, 5, 6, big / 4, 7.0)));
  CHECK(same(ld_calls_native(third),
             native_scale(third, 3) + native_mix(1, third, 2.0, third, 3.0f, 4) +
                 native_spill(third, 1, 2, 3, 4, 5, 6, third, 7.0)));
  CHECK(same(ld_discards(third), third + 1));
  CHECK(same(ld_pointer()(third, 1), third + 1));
  CHECK(same(ld_through_pointer(native_scale, third), third * 2));

  // Classes holding a long double (#1910).
  CHECK(same(ld_one({third}, big / 4).x, third * 2 + big / 4));
  CHECK(same(ld_array({{third}}).x[0], -third));
  LdBase base;
  base.x = third;
  CHECK(same(ld_base(3, base).x, third * 3));
  CHECK(same(ld_union({third}).x, third + 1));
  LdWords words;
  words.x = third;
  CHECK(same(ld_words(words).x, third / 2));
  LdInt with_int;
  with_int.x = third;
  CHECK(same(ld_int(with_int).x, third - 1));
  const LdTagged tagged = ld_tagged({4, third}, {tiny});
  CHECK(tagged.tag == 5 && same(tagged.x, third + tiny));
  CHECK(same(ld_records({1}, {2}, {3}, {4}, {5}, {6}, {third}, 8, -third, 0.5),
             1 + 2.0L * 2 + 3.0L * 3 + 4.0L * 4 + 5.0L * 5 + 6.0L * 6 + third * 7 + 8 * 8 + -third * 9 + 0.5 * 10));
  LdWords native_w;
  native_w.x = third;
  CHECK(same(ld_records_native(third), native_one({third}, 3, {third + 1}).x + native_words(native_w).x));

  if (failures) std::printf("%d failures\n", failures);
  return failures != 0;
}
