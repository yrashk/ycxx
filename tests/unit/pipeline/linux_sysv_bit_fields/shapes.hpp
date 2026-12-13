// System V AMD64 records of up to two eightbytes with bit-fields or alignment specifiers, by value
// (psABI §3.2.3, #1933). A bit-field is INTEGER over the bytes its bits occupy, whatever its
// neighbours are; an alignment specifier's padding is NO_CLASS.
struct B1 { int a : 3; };                                  // INTEGER
struct B2 { int a : 3; int b : 29; };                      // INTEGER: one int unit
struct B3 { char c; int a : 5; unsigned d : 20; };         // INTEGER
struct B4 { float f; int a : 3; };                         // INTEGER: the bit-field wins over SSE
struct B5 { double d; int a : 7; float g; };               // SSE, INTEGER
struct B6 { int a : 1; double d; };                        // INTEGER, SSE
struct B7 { unsigned a : 20; unsigned b : 20; unsigned c : 30; };  // INTEGER, INTEGER: b starts a new unit
struct BA { float f; float g; unsigned h : 4; };           // SSE, INTEGER
struct BN { B1 b; double d; };                             // through a member class
struct BB { int a : 3; float g; double d; };               // INTEGER, SSE
struct BC { double d; float f; unsigned u : 12; };         // SSE, INTEGER
struct A1 { alignas(16) long a; };                         // INTEGER, NO_CLASS: one GPR
struct alignas(16) A2 { long a; };                         // INTEGER, NO_CLASS
struct A3 { int a; alignas(8) int b; };                    // INTEGER, INTEGER
struct alignas(16) A5 { double d; };                       // SSE, NO_CLASS
struct alignas(16) A6 { long a, b; };                      // INTEGER, INTEGER, 16-byte aligned on the stack
struct alignas(16) A8 { float f; };                        // SSE (four bytes), NO_CLASS

#define SHAPES(X) X(B1) X(B2) X(B3) X(B4) X(B5) X(B6) X(B7) X(BA) X(BN) X(BB) X(BC) \
                  X(A1) X(A2) X(A3) X(A5) X(A6) X(A8)

// make_T builds one from n; take_T folds its members into a long; echo_T and many_T mix it with
// scalars and, in many_T, more records than the registers hold.
#define DECLARE(T)                                                                 \
  T make_##T(int n) noexcept;                                                      \
  long take_##T(T a) noexcept;                                                     \
  T echo_##T(int i, T a, double d, T b, long e, T c) noexcept;                     \
  long many_##T(T a, T b, T c, T d, T e, T f, T g, int i, double dd, T h) noexcept;
SHAPES(DECLARE)

template <class T> T put(int n) noexcept;
template <> inline B1 put(int n) noexcept { B1 r{}; r.a = n % 4; return r; }
inline long get(B1 a) noexcept { return a.a; }
template <> inline B2 put(int n) noexcept { B2 r{}; r.a = n % 4; r.b = n * 3; return r; }
inline long get(B2 a) noexcept { return a.a + a.b * 7L; }
template <> inline B3 put(int n) noexcept { B3 r{}; r.c = char(n % 100); r.a = n % 16; r.d = n * 1000u; return r; }
inline long get(B3 a) noexcept { return a.c + a.a * 3L + a.d * 5L; }
template <> inline B4 put(int n) noexcept { B4 r{}; r.f = n + 0.5f; r.a = n % 4; return r; }
inline long get(B4 a) noexcept { return long(a.f * 2) + a.a * 3L; }
template <> inline B5 put(int n) noexcept { B5 r{}; r.d = n + 0.25; r.a = n % 32; r.g = n * 2.0f; return r; }
inline long get(B5 a) noexcept { return long(a.d * 4) + a.a * 3L + long(a.g) * 5; }
template <> inline B6 put(int n) noexcept { B6 r{}; r.a = -(n & 1); r.d = n + 0.75; return r; }
inline long get(B6 a) noexcept { return a.a + long(a.d * 4); }
template <> inline B7 put(int n) noexcept { B7 r{}; r.a = n * 1003u; r.b = n * 7u; r.c = n * 100003u; return r; }
inline long get(B7 a) noexcept { return long(a.a) + long(a.b) * 3 + long(a.c) * 5; }
template <> inline BA put(int n) noexcept { BA r{}; r.f = n * 0.5f; r.g = n + 1.0f; r.h = n % 16; return r; }
inline long get(BA a) noexcept { return long(a.f * 2) + long(a.g) * 3 + a.h * 5L; }
template <> inline BN put(int n) noexcept { BN r{}; r.b.a = n % 4; r.d = n * 0.5; return r; }
inline long get(BN a) noexcept { return a.b.a + long(a.d * 2) * 3; }
template <> inline BB put(int n) noexcept { BB r{}; r.a = n % 4; r.g = n * 0.5f; r.d = n + 0.25; return r; }
inline long get(BB a) noexcept { return a.a + long(a.g * 2) * 3 + long(a.d * 4) * 5; }
template <> inline BC put(int n) noexcept { BC r{}; r.d = n + 0.25; r.f = n * 0.5f; r.u = n * 7u; return r; }
inline long get(BC a) noexcept { return long(a.d * 4) + long(a.f * 2) * 3 + long(a.u) * 5; }
template <> inline A1 put(int n) noexcept { A1 r{}; r.a = n * 11L; return r; }
inline long get(A1 a) noexcept { return a.a; }
template <> inline A2 put(int n) noexcept { A2 r{}; r.a = n * 13L; return r; }
inline long get(A2 a) noexcept { return a.a; }
template <> inline A3 put(int n) noexcept { A3 r{}; r.a = n; r.b = -n * 5; return r; }
inline long get(A3 a) noexcept { return a.a + a.b * 3L; }
template <> inline A5 put(int n) noexcept { A5 r{}; r.d = n + 0.5; return r; }
inline long get(A5 a) noexcept { return long(a.d * 2); }
template <> inline A6 put(int n) noexcept { A6 r{}; r.a = n; r.b = n * 17L; return r; }
inline long get(A6 a) noexcept { return a.a + a.b * 3; }
template <> inline A8 put(int n) noexcept { A8 r{}; r.f = n * 0.25f; return r; }
inline long get(A8 a) noexcept { return long(a.f * 4); }
