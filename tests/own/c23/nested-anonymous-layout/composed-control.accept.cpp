// [class.union.anon] and [support.types.layout]. Add each arm's offset to its field offset.
struct Small { int i; int j; };
struct Wide { long k; long l; };
struct Sample {
    char lead;
    union { Small s; Wide w; };
    int end;
};

static_assert(alignof(Sample) == 8);
static_assert(sizeof(Sample) == 32);
static_assert(__builtin_offsetof(Sample, s) + __builtin_offsetof(Small, i) == 8);
static_assert(__builtin_offsetof(Sample, s) + __builtin_offsetof(Small, j) == 12);
static_assert(__builtin_offsetof(Sample, w) + __builtin_offsetof(Wide, k) == 8);
static_assert(__builtin_offsetof(Sample, w) + __builtin_offsetof(Wide, l) == 16);
static_assert(__builtin_offsetof(Sample, end) == 24);
