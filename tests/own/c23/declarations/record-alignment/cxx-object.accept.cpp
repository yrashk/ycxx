// [dcl.align] and [expr.alignof]. Stronger placement leaves the record type unchanged.
struct Sample { int code; int count; };
extern "C" {
alignas(32) Sample aligned_sample = {97, 103};
}
static_assert(alignof(Sample) == 4);
static_assert(sizeof(Sample) == 8);
