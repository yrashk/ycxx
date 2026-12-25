// [dcl.link] and [basic.def]. The header supplies two declarations of the same object.
extern "C" {
#include "entry.h"
}
static_assert(__is_same(decltype(entry), struct Entry));
