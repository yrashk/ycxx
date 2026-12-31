// N3096 6.7.2.1 and 7.21. Only union leaves occupy the same storage.
#include "sample.h"
static_assert(__builtin_offsetof(struct Sample, code) == __builtin_offsetof(struct Sample, alias));
static_assert(__builtin_offsetof(struct Sample, start) < __builtin_offsetof(struct Sample, end));
static_assert(__builtin_offsetof(struct Sample, end) < __builtin_offsetof(struct Sample, code));
static_assert(__builtin_offsetof(struct Sample, code) < __builtin_offsetof(struct Sample, level));

// N3096 6.7.2.3 example 1. Anonymous members can match across definitions.
struct Repeat { struct { int x; }; union { int a; int b; }; };
struct Repeat { struct { int x; }; union { int a; int b; }; };
