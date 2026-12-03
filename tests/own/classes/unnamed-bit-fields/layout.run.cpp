// #307, [class.bit]/2: an unnamed bit-field takes its bits in the layout, and `T : 0` moves the
// next field to T's next allocation unit. On x86-64 Linux and arm64 Darwin only a field wider than
// its type raises the record's alignment; on aarch64-linux-gnu every one does
// (aarch64-linux-layout.accept.cpp). Sizes, alignments and offsets as GCC 16 and Clang 23 have them.
// GCC 16 lays out arm64 Darwin as aarch64-linux-gnu, and so does ycxx's -fcompat=gcc
// (tests/daemon/compatibility.py); Clang and ycxx's other modes do not.
// EXIT: 0
#if defined(__aarch64__) && (defined(__linux__) || (!defined(__clang__) && !defined(__ycxx__)))
#define ABI(other, aapcs64_linux) aapcs64_linux
#else
#define ABI(other, aapcs64_linux) other
#endif

struct Timex { int tai; int :32; int :32; int :32; int :32; };  // glibc's <bits/timex.h>
static_assert(sizeof(Timex) == 20 && alignof(Timex) == 4);

struct A { char a; int :3; char b; };
static_assert(sizeof(A) == ABI(3, 4) && alignof(A) == ABI(1, 4) && __builtin_offsetof(A, b) == 2);
struct B { char a; int :0; char b; };
static_assert(sizeof(B) == ABI(5, 8) && alignof(B) == ABI(1, 4) && __builtin_offsetof(B, b) == 4);
struct C { char a; long :0; };
static_assert(sizeof(C) == 8 && alignof(C) == ABI(1, 8));
struct D { char a; long long :0; char b; };
static_assert(sizeof(D) == ABI(9, 16) && __builtin_offsetof(D, b) == 8);
struct F { char a; int :0; };
static_assert(sizeof(F) == 4 && alignof(F) == ABI(1, 4));
struct G { char a; char :0; char b; };
static_assert(sizeof(G) == 2 && alignof(G) == 1 && __builtin_offsetof(G, b) == 1);
struct H { char a; int :24; char b; };
static_assert(sizeof(H) == ABI(5, 8) && __builtin_offsetof(H, b) == 4);
struct I { char a; long :3; };
static_assert(sizeof(I) == ABI(2, 8) && alignof(I) == ABI(1, 8));
struct J { char a; int :9; char b; };
static_assert(sizeof(J) == 4 && __builtin_offsetof(J, b) == 3);
struct K { short a; char :0; short :0; char b; };
static_assert(sizeof(K) == 4 && alignof(K) == 2 && __builtin_offsetof(K, b) == 2);
struct N { char a; int b : 3; int :0; char c; };
static_assert(sizeof(N) == 8 && alignof(N) == 4 && __builtin_offsetof(N, c) == 4);
struct Z { int :0; char a; };
static_assert(sizeof(Z) == ABI(1, 4) && __builtin_offsetof(Z, a) == 0);
struct Mixed { char a; char b : 3; int :0; char :0; char c; };
static_assert(sizeof(Mixed) == ABI(5, 8) && __builtin_offsetof(Mixed, c) == 4);

// Wider than its type: the allocation unit's alignment counts on every target.
struct W1 { char a; int :40; char b; };
static_assert(sizeof(W1) == 12 && alignof(W1) == 4 && __builtin_offsetof(W1, b) == 9);
struct W2 { char a; char :12; char b; };
static_assert(sizeof(W2) == 4 && alignof(W2) == 1 && __builtin_offsetof(W2, b) == 3);

// Itanium §1.1: only a zero-width unnamed bit-field leaves a class empty.
struct S0 { int :0; };
struct S3 { int :3; };
struct E0 : S0 { char c; };
static_assert(__is_empty(S0) && !__is_empty(S3));
static_assert(sizeof(S0) == ABI(1, 4) && sizeof(S3) == ABI(1, 4) && sizeof(E0) == ABI(1, 4));

// Their bits are data for the base subobject that follows them: tail padding is reused after them.
struct F2 { F2() {} char a; int :0; };
struct G2 : F2 { char c; };
static_assert(sizeof(G2) == ABI(5, 8));
struct F3 { F3() {} char a; int :3; };
struct G3 : F3 { char c; };
static_assert(sizeof(G3) == ABI(3, 4));

// Not members: aggregate initialization ([dcl.init.aggr]/2) and defaulted comparison
// ([class.compare.default]) pass them by.
struct P {
  int a;
  int :5;
  int b;
  int :0;
  int c;
  friend constexpr bool operator==(const P&, const P&) = default;
};
static_assert(sizeof(P) == 16 && __builtin_offsetof(P, b) == 8 && __builtin_offsetof(P, c) == 12);
static_assert(__is_aggregate(P) && __is_standard_layout(P) && __is_trivially_copyable(P));
constexpr P p{1, 2, 3};
static_assert(p.a == 1 && p.b == 2 && p.c == 3);
constexpr P q{.a = 1, .b = 2, .c = 3};
static_assert(p == q && !(p == P{1, 2, 4}));

struct Q { int a; int b : 5; int :3; int c; };
static_assert(sizeof(Q) == 12 && __builtin_offsetof(Q, c) == 8);

// GCC and Clang pair unnamed bit-fields too for layout compatibility.
struct L1 { int a; int :3; int b; };
struct L2 { int a; int :3; int b; };
struct L3 { int a; int b; };
struct L4 { int a; int :4; int b; };
static_assert(__is_layout_compatible(L1, L2) && !__is_layout_compatible(L1, L3) && !__is_layout_compatible(L1, L4));

struct R { int a; int :8; int :0; short b; char c; };

// By reference: on x86-64 Linux a record with a bit-field, named or not, has no native System V
// classification yet (#1910).
[[gnu::noinline]] int sum(const R& r) { return r.a + r.b + r.c; }
[[gnu::noinline]] void make(R& out, int a) { out = R{a, short(a + 1), char(a + 2)}; }

int main() {
  P x{1, 2, 3};
  P y = x;
  // `int :5` holds the low bits of byte 4; changing them leaves the members, and so equality, as
  // they were.
  reinterpret_cast<unsigned char*>(&y)[4] ^= 0x1f;
  if (y.a != 1 || y.b != 2 || y.c != 3) return 1;
  if (!(x == y)) return 2;
  R r{};
  make(r, 10);
  if (r.a != 10 || r.b != 11 || r.c != 12 || sum(r) != 33) return 3;
  Timex t{7};
  if (t.tai != 7) return 4;
  A a{'x', 'y'};
  if (a.a != 'x' || a.b != 'y') return 5;
  G2 g2;
  G3 g3;
  if (reinterpret_cast<char*>(&g2.c) - reinterpret_cast<char*>(&g2) != 4) return 6;
  if (reinterpret_cast<char*>(&g3.c) - reinterpret_cast<char*>(&g3) != 2) return 7;
  return 0;
}
