// System V AMD64 classes of records by value (psABI §3.2.3): SSE eightbytes in XMM registers,
// mixed INTEGER and SSE ones, union members merged per eightbyte with INTEGER winning (#642),
// and trivially copyable records over two eightbytes on the stack, MEMORY (#641).
struct P { double x, y; };            // SSE, SSE
struct F2 { float a, b; };            // one SSE eightbyte holding two floats
struct F3 { float a, b, c; };         // SSE (two floats), SSE (one float)
struct F1 { float a; };               // SSE, four bytes
struct DL { double d; long l; };      // SSE, INTEGER
struct LD { long l; double d; };      // INTEGER, SSE
struct IF { int i; float f; };        // INTEGER: an int and a float share the eightbyte
struct FID { float f; int i; double d; };  // INTEGER, SSE
struct Nested { P p; };               // through a member class
struct Arr { double v[2]; };          // through an array
struct Base { double b; };
struct Derived : Base { int k; };     // SSE from the base, INTEGER
// A tagged union (libycxx's basic_format_arg shape): INTEGER, INTEGER after merging.
struct A { int kind; union { long long i; double d; const void* p; } u; };
union FD { float f; double d; };      // SSE
union DI { double d; int i; };        // INTEGER wins
struct E {};
struct WithEmpty { E e; double d; };  // NO_CLASS bytes leave the double's eightbyte SSE

// MEMORY: by value on the stack, results through the hidden pointer.
struct Big { long a, b, c; };
struct BigF { double a, b, c; };
struct alignas(16) Wide { long a, b, c; };
struct Tagged { int kind; union { long long i; double d; long double ld; const void* p; } u; };  // 32 bytes

P make_p(double a) noexcept;
double dot(P p, P q) noexcept;
F2 make_f2(float a) noexcept;
float sum_f2(F2 v) noexcept;
F3 make_f3(float a) noexcept;
float sum_f3(F3 v) noexcept;
F1 make_f1(float a) noexcept;
float get_f1(F1 v, float scale) noexcept;
DL make_dl(double d, long l) noexcept;
double sum_dl(DL v) noexcept;
LD make_ld(long l, double d) noexcept;
double sum_ld(LD v) noexcept;
IF make_if(int i, float f) noexcept;
float sum_if(IF v) noexcept;
FID make_fid(float f, int i, double d) noexcept;
double sum_fid(FID v) noexcept;
Nested make_nested(double a) noexcept;
double sum_nested(Nested n, Arr a) noexcept;
Arr make_arr(double a) noexcept;
Derived make_derived(double b, int k) noexcept;
double sum_derived(Derived d) noexcept;
A make_a(int kind, long long i) noexcept;
A make_a_double(double d) noexcept;
long long use_a(A a) noexcept;
FD make_fd(double d) noexcept;
double get_fd(FD v) noexcept;
DI make_di(int i) noexcept;
int get_di(DI v) noexcept;
WithEmpty make_with_empty(double d) noexcept;
double get_with_empty(WithEmpty w) noexcept;
// Seven doubles leave one XMM register: `p` goes whole to the stack and `z` takes XMM7.
double xmm_spill(double a, double b, double c, double d, double e, double f, double g, P p, double z) noexcept;
// Six longs fill the GPRs: `v` goes whole to the stack although XMM registers are left, and
// `z` still takes XMM0.
double gpr_spill(long a, long b, long c, long d, long e, long f, LD v, double z) noexcept;
// Five longs leave one GPR: `v` fits (one GPR, one XMM register), then `w` goes to the stack.
double mixed_fill(long a, long b, long c, long d, long e, DL v, LD w, long z) noexcept;
struct Holder {
  double scale;
  P scaled(P p) const noexcept;
};
using PMaker = P (*)(double) noexcept;
PMaker p_maker() noexcept;

Big make_big(long x) noexcept;
long sum_big(Big b) noexcept;
BigF make_bigf(double x) noexcept;
double sum_bigf(long a, BigF b, double c) noexcept;
long sum_wide(int pad, Wide w, long z) noexcept;
Tagged make_tagged(int kind, long long i) noexcept;
long long use_tagged(Tagged t, long long z) noexcept;
// Neither copyable nor movable, holding a class member (libycxx's __fmt_context and
// __dynamic_format_string shape): not trivial for calls, by the address of the object.
struct View { const char* p; unsigned long n; };
struct Pinned {
  View v;
  Pinned(View x) noexcept;
  Pinned(const Pinned&) = delete;
};
Pinned make_pinned(const char* p, unsigned long n) noexcept;
unsigned long take_pinned(Pinned p, long z) noexcept;
// Registers stay available after a MEMORY argument.
long after_memory(Big b, long a, long c, long d, long e, long f, long g, long h) noexcept;
