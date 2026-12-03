// x87 long double (#645), compiled by ycxx: arithmetic, comparisons, conversions, the GNU
// classification builtins, memory, control flow, and calls in both directions with natively
// compiled code. A long double passes in memory and returns in ST0 (AMD64 psABI §3.2.3).

long double native_scale(long double x, int k);
long double native_mix(int a, long double b, double c, long double d, float e, long long f);
long double native_spill(long double a, int b, int c, int d, int e, int f, int g, long double h, double i);

long double ld_add(long double a, long double b) { return a + b; }
long double ld_sub(long double a, long double b) { return a - b; }
long double ld_mul(long double a, long double b) { return a * b; }
long double ld_div(long double a, long double b) { return a / b; }
long double ld_neg(long double a) { return -a; }
long double ld_fabs(long double a) { return __builtin_fabsl(a); }
long double ld_compound(long double a) {
  a *= 3;
  a -= 0.5L;
  return ++a;
}

bool ld_eq(long double a, long double b) { return a == b; }
bool ld_ne(long double a, long double b) { return a != b; }
bool ld_lt(long double a, long double b) { return a < b; }
bool ld_le(long double a, long double b) { return a <= b; }
bool ld_gt(long double a, long double b) { return a > b; }
bool ld_ge(long double a, long double b) { return a >= b; }
bool ld_truth(long double a) { return a; }

float ld_to_float(long double a) { return a; }
double ld_to_double(long double a) { return a; }
long double ld_from_float(float a) { return a; }
long double ld_from_double(double a) { return a; }
int ld_to_int(long double a) { return int(a); }
unsigned ld_to_unsigned(long double a) { return unsigned(a); }
long long ld_to_long_long(long double a) { return (long long)a; }
unsigned long long ld_to_unsigned_long_long(long double a) { return (unsigned long long)a; }
__int128 ld_to_int128(long double a) { return (__int128)a; }
long double ld_from_short(short a) { return a; }
long double ld_from_int(int a) { return a; }
long double ld_from_unsigned(unsigned a) { return a; }
long double ld_from_long_long(long long a) { return a; }
long double ld_from_unsigned_long_long(unsigned long long a) { return a; }
long double ld_from_unsigned_int128(unsigned __int128 a) { return a; }

int ld_isnan(long double a) { return __builtin_isnan(a); }
int ld_signbit(long double a) { return __builtin_signbit(a); }
int ld_issignaling(long double a) { return __builtin_issignaling(a); }

long double ld_constant() { return 0.1L; }
long double ld_infinity() { return __builtin_infl(); }
long double ld_nan() { return __builtin_nanl("0x15"); }
long double ld_global = -1.25e-4000L;
long double ld_read_global() { return ld_global; }

void ld_store(long double* p, long double v) { *p = v; }
long double ld_sum(const long double* p, int n) {
  long double s = 0;
  for (int i = 0; i < n; ++i) s += p[i];
  return s;
}
long double ld_select(bool c, long double a, long double b) { return c ? a : b; }
long double ld_max(long double a, long double b) { return a < b ? b : a; }

struct Holder {
  int tag;
  long double value;
};
long double ld_member(const Holder& h) { return h.value * h.tag; }

long double ld_mix(int a, long double b, double c, long double d, float e, long long f) {
  return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000;
}
// Six INTEGER arguments fill their registers, so `h` follows `a` on the stack.
long double ld_spill(long double a, int b, int c, int d, int e, int f, int g, long double h, double i) {
  return a + b + c + d + e + f + g + h * 2 + i;
}

long double ld_calls_native(long double x) {
  return native_scale(x, 3) + native_mix(1, x, 2.0, x, 3.0f, 4) + native_spill(x, 1, 2, 3, 4, 5, 6, x, 7.0);
}

// A discarded result still leaves ST0: more calls than the eight x87 registers must not overflow it.
long double ld_discards(long double x) {
  for (int i = 0; i < 20; ++i) native_scale(x, i);
  return x + 1;
}

long double (*ld_pointer())(long double, long double) { return ld_add; }
long double ld_through_pointer(long double (*f)(long double, int), long double x) { return f(x, 2); }
