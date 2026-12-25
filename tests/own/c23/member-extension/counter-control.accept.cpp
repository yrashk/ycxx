// [class.mem.general] and [dcl.array]. The GNU prefix preserves member types.
#include "counter.h"
static_assert(__is_same(decltype(Counter::whole), unsigned long long));
static_assert(__is_same(decltype(Envelope::code), unsigned int));
static_assert(sizeof(Counter) == sizeof(unsigned long long));
