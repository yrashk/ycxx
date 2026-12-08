#pragma once

// Empty classes through pointers and C variadic functions: NO_CLASS up to 16 bytes takes no
// register or stack slot there either, as GCC and Clang agree (#641).
struct E {};
struct A : E {};
struct B : E {};
struct D3 : A, B {};
struct W { E e[16]; };

constexpr long first = 0x5eed5eed5eedL, second = 0x0dd5eed0dd5L;

long scan(int n, ...);  // the slots before `first` * 10, plus 1 when `second` follows it
long fixed(long a, E, long b, W last, ...);
long stack(long a, long b, long c, long d, long e, long f, E, long g, D3 last, ...);
long plain(long a, E, long b, W, long c);
E make(long, ...);
