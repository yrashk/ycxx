// N3096 6.2.8, 6.7.5 and 6.7.10. N3220 6.2.8, 6.7.6 and 6.7.11.
// REQUIRES: linux-x86_64
// PARITY: #3424 covers hosted mixed-object runs elsewhere. The daemon checks all three native object targets.
// PEER: placement-observer.c
// EXIT: 0
struct Sample { int code; int count; };

struct Sample ordinary = {13, 29};
struct Sample alignas(8) small = {31, 47};
extern struct Sample middle;
alignas(16) struct Sample middle = {53, 61};
alignas(32) extern struct Sample large;
alignas(32) struct Sample large = {73, 89};

static_assert(alignof(struct Sample) == 4);
static_assert(sizeof(struct Sample) == 8);
static_assert(__builtin_offsetof(struct Sample, count) == 4);
