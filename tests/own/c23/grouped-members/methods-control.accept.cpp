// [dcl.link], [dcl.ptr] and [dcl.fct]. The two spellings use the same function linkage.
extern "C" {
#include "methods.h"
}
static_assert(__is_same(decltype(Methods::close), Close));
static_assert(__is_same(decltype(Methods::read), Read));
static_assert(sizeof(Methods) == sizeof(Aliased));
static_assert(alignof(Methods) == alignof(Aliased));
