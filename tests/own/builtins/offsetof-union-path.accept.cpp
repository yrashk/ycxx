// [class.union.anon] and [support.types.layout]. Name the first arm explicitly in C++.
// XFAIL: ycxx C++ compound offsetof designators remain unsupported (#248).
struct Small { int i; int j; };
struct Wide { long k; long l; };
struct Sample {
    char lead;
    union { Small s; Wide w; };
    int end;
};
static_assert(alignof(Sample) == 8);
static_assert(sizeof(Sample) == 32);
static_assert(__builtin_offsetof(Sample, s.i) == 8);
static_assert(__builtin_offsetof(Sample, s.j) == 12);
static_assert(__builtin_offsetof(Sample, w.k) == 8);
static_assert(__builtin_offsetof(Sample, w.l) == 16);
static_assert(__builtin_offsetof(Sample, end) == 24);
