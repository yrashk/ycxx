// #307, [class.bit]/2 on aarch64-linux-gnu: an unnamed bit-field's declared type raises the
// record's alignment, zero-width or not, as GCC 16 and Clang 23 lay it out there; x86-64 Linux and
// arm64 Darwin do not (layout.run.cpp).
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target

struct Timex { int tai; int :32; int :32; int :32; int :32; };  // glibc's <bits/timex.h>
static_assert(sizeof(Timex) == 20 && alignof(Timex) == 4);

struct A { char a; int :3; char b; };
static_assert(sizeof(A) == 4 && alignof(A) == 4 && __builtin_offsetof(A, b) == 2);
struct B { char a; int :0; char b; };
static_assert(sizeof(B) == 8 && alignof(B) == 4 && __builtin_offsetof(B, b) == 4);
struct C { char a; long :0; };
static_assert(sizeof(C) == 8 && alignof(C) == 8);
struct D { char a; long long :0; char b; };
static_assert(sizeof(D) == 16 && alignof(D) == 8 && __builtin_offsetof(D, b) == 8);
struct I { char a; long :3; };
static_assert(sizeof(I) == 8 && alignof(I) == 8);
struct K { short a; char :0; short :0; char b; };
static_assert(sizeof(K) == 4 && alignof(K) == 2 && __builtin_offsetof(K, b) == 2);
struct Z { int :0; char a; };
static_assert(sizeof(Z) == 4 && alignof(Z) == 4 && __builtin_offsetof(Z, a) == 0);
struct W2 { char a; char :12; char b; };
static_assert(sizeof(W2) == 4 && alignof(W2) == 1 && __builtin_offsetof(W2, b) == 3);

struct S0 { int :0; };
struct E0 : S0 { char c; };
static_assert(__is_empty(S0) && sizeof(S0) == 4 && alignof(S0) == 4 && sizeof(E0) == 4);

struct F3 { F3() {} char a; int :3; };
struct G3 : F3 { char c; };
static_assert(sizeof(F3) == 4 && sizeof(G3) == 4);
