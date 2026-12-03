#include "shapes.hpp"

P make_p(double a) noexcept { return P{a, a * 2}; }
double dot(P p, P q) noexcept { return p.x * q.x + p.y * q.y; }
F2 make_f2(float a) noexcept { return F2{a, a + 1}; }
float sum_f2(F2 v) noexcept { return v.a * 10 + v.b; }
F3 make_f3(float a) noexcept { return F3{a, a + 1, a + 2}; }
float sum_f3(F3 v) noexcept { return v.a * 100 + v.b * 10 + v.c; }
F1 make_f1(float a) noexcept { return F1{a}; }
float get_f1(F1 v, float scale) noexcept { return v.a * scale; }
DL make_dl(double d, long l) noexcept { return DL{d, l}; }
double sum_dl(DL v) noexcept { return v.d * 10 + double(v.l); }
LD make_ld(long l, double d) noexcept { return LD{l, d}; }
double sum_ld(LD v) noexcept { return double(v.l) * 10 + v.d; }
IF make_if(int i, float f) noexcept { return IF{i, f}; }
float sum_if(IF v) noexcept { return float(v.i) * 10 + v.f; }
FID make_fid(float f, int i, double d) noexcept { return FID{f, i, d}; }
double sum_fid(FID v) noexcept { return double(v.f) * 100 + double(v.i) * 10 + v.d; }
Nested make_nested(double a) noexcept { return Nested{P{a, -a}}; }
double sum_nested(Nested n, Arr a) noexcept { return n.p.x * 1000 + n.p.y * 100 + a.v[0] * 10 + a.v[1]; }
Arr make_arr(double a) noexcept { return Arr{{a, a / 2}}; }
Derived make_derived(double b, int k) noexcept {
  Derived d;
  d.b = b;
  d.k = k;
  return d;
}
double sum_derived(Derived d) noexcept { return d.b * 10 + double(d.k); }
A make_a(int kind, long long i) noexcept {
  A a{};
  a.kind = kind;
  a.u.i = i;
  return a;
}
A make_a_double(double d) noexcept {
  A a{};
  a.kind = 2;
  a.u.d = d;
  return a;
}
long long use_a(A a) noexcept { return a.kind == 2 ? (long long)(a.u.d * 4) : a.kind * 1000 + a.u.i; }
FD make_fd(double d) noexcept {
  FD v;
  v.d = d;
  return v;
}
double get_fd(FD v) noexcept { return v.d; }
DI make_di(int i) noexcept {
  DI v;
  v.i = i;
  return v;
}
int get_di(DI v) noexcept { return v.i; }
WithEmpty make_with_empty(double d) noexcept { return WithEmpty{{}, d}; }
double get_with_empty(WithEmpty w) noexcept { return w.d; }
double xmm_spill(double a, double b, double c, double d, double e, double f, double g, P p, double z) noexcept {
  return a + b + c + d + e + f + g + p.x * 100 + p.y * 1000 + z * 10000;
}
double gpr_spill(long a, long b, long c, long d, long e, long f, LD v, double z) noexcept {
  return double(a + b + c + d + e + f) + double(v.l) * 100 + v.d * 1000 + z * 10000;
}
double mixed_fill(long a, long b, long c, long d, long e, DL v, LD w, long z) noexcept {
  return double(a + b + c + d + e) + v.d * 100 + double(v.l) * 1000 + double(w.l) * 10000 + w.d * 100000 +
         double(z) * 1000000;
}
P Holder::scaled(P p) const noexcept { return P{p.x * scale, p.y * scale}; }
static P doubled(double a) noexcept { return P{a * 2, a * 4}; }
PMaker p_maker() noexcept { return doubled; }

Big make_big(long x) noexcept { return Big{x, x + 1, x + 2}; }
long sum_big(Big b) noexcept { return b.a * 100 + b.b * 10 + b.c; }
BigF make_bigf(double x) noexcept { return BigF{x, x * 2, x * 3}; }
double sum_bigf(long a, BigF b, double c) noexcept { return double(a) + b.a * 10 + b.b * 100 + b.c * 1000 + c * 10000; }
long sum_wide(int pad, Wide w, long z) noexcept { return pad + w.a * 10 + w.b * 100 + w.c * 1000 + z * 10000; }
Tagged make_tagged(int kind, long long i) noexcept {
  Tagged t{};
  t.kind = kind;
  t.u.i = i;
  return t;
}
long long use_tagged(Tagged t, long long z) noexcept { return t.kind * 1000 + t.u.i + z * 100000; }
long after_memory(Big b, long a, long c, long d, long e, long f, long g, long h) noexcept {
  return b.a + b.b + b.c + a * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000 + g * 1000000 + h * 10000000;
}
Pinned::Pinned(View x) noexcept : v(x) {}
Pinned make_pinned(const char* p, unsigned long n) noexcept { return Pinned(View{p, n}); }
unsigned long take_pinned(Pinned p, long z) noexcept { return p.v.n * 10 + (unsigned long)(p.v.p[0] - 'a') + z * 100; }
