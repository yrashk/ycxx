extern "C" {
#include "api.h"
}
static_assert(sizeof(Sample) == 12 && alignof(Sample) == 4);
static_assert(__builtin_offsetof(Sample, guard) == 4);
static_assert(__builtin_offsetof(Sample, key) == 8);
#include "caller.h"
