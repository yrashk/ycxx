// N3096 6.7.2.1p22 and 7.21. The union's larger arm determines its size and alignment.
struct Sample {
    char lead;
    union {
        struct { int i; int j; };
        struct { long k; long l; } w;
    };
    int end;
};
static_assert(alignof(struct Sample) == 8);
static_assert(sizeof(struct Sample) == 32);
static_assert(__builtin_offsetof(struct Sample, i) == 8);
static_assert(__builtin_offsetof(struct Sample, j) == 12);
static_assert(__builtin_offsetof(struct Sample, w) == 8);
static_assert(__builtin_offsetof(struct Sample, w.k) == 8);
static_assert(__builtin_offsetof(struct Sample, w.l) == 16);
static_assert(__builtin_offsetof(struct Sample, end) == 24);
