// [class.mem], [class.nest] and [expr.sizeof]. The named subobjects retain distinct types.
struct Meter;
struct Meter {
    struct { int sample; } low;
    struct { int sample; } high;
    union { int sample; unsigned char raw[4]; } const current;
    unsigned short sample;
};
static_assert(!__is_same(decltype(Meter::low), decltype(Meter::high)));
static_assert(sizeof(Meter) == 16);
