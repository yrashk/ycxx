// [dcl.array] and [expr.sizeof]. The bound counts bytes and the stamp follows them.
#include "visible-enumerators.accept.c"
static_assert(sizeof(Buffer::data) == 33025);
static_assert(__builtin_offsetof(Buffer, data) == 1);
static_assert(__builtin_offsetof(Buffer, stamp) == 33026);
static_assert(alignof(Buffer) == 2 && sizeof(Buffer) == 33028);
