#pragma once

// Classes of empty classes larger than two eightbytes: GCC keeps them NO_CLASS, so they take no
// register or stack slot and no hidden result pointer; -fcompat=gcc follows it (#641).
struct E {};
struct Big { E e[17]; };
struct Huge { E e[65]; };

extern long seen;
long take(long a, long b, long c, long d, long e, long f, Big, long g, Huge, long h) noexcept;
Big make(long x) noexcept;
