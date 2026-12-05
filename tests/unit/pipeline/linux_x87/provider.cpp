// x87 long double (#645), compiled by ycxx: arithmetic, comparisons, conversions, the GNU
// classification builtins, memory, control flow, and calls in both directions with natively
// compiled code. A long double passes in memory and returns in ST0 (AMD64 psABI §3.2.3), and so
// does a class holding one alone (X87 then X87UP, #1910).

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

// Classes holding a long double (#1910): X87 and X87UP alone (`LdOne`, `LdArray`, `LdBase`,
// `LdUnion`) pass in memory and return in ST0; a union whose INTEGER member covers both eightbytes
// (`LdWords`) uses two GPRs; merged with other classes (`LdInt`) or larger (`LdTagged`) it is MEMORY.
struct LdOne { long double x; };
struct LdArray { long double x[1]; };
struct LdEmpty {};
struct LdBase : LdEmpty { long double x; };
union LdUnion { long double x; };
union LdWords { long double x; unsigned long long w[2]; };
union LdInt { long double x; int i; };
struct LdTagged { int tag; long double x; };
LdOne native_one(LdOne a, int k, LdOne b);
LdWords native_words(LdWords a);

LdOne ld_one(LdOne a, long double b) { return {a.x * 2 + b}; }
LdArray ld_array(LdArray a) { return {{-a.x[0]}}; }
LdBase ld_base(int k, LdBase a) {
  LdBase r;
  r.x = a.x * k;
  return r;
}
LdUnion ld_union(LdUnion a) { return {a.x + 1}; }
LdWords ld_words(LdWords a) {
  LdWords r;
  r.x = a.x / 2;
  return r;
}
LdInt ld_int(LdInt a) {
  LdInt r;
  r.x = a.x - 1;
  return r;
}
LdTagged ld_tagged(LdTagged a, LdOne b) { return {a.tag + 1, a.x + b.x}; }
// Seven records and a long double take no registers; the int and the double still use theirs.
long double ld_records(LdOne a, LdOne b, LdOne c, LdOne d, LdOne e, LdOne f, LdOne g, int h, long double i, double j) {
  return a.x + b.x * 2 + c.x * 3 + d.x * 4 + e.x * 5 + f.x * 6 + g.x * 7 + h * 8 + i * 9 + j * 10;
}
long double ld_records_native(long double x) {
  LdWords w;
  w.x = x;
  return native_one({x}, 3, {x + 1}).x + native_words(w).x;
}
