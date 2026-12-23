// [dcl.link] and [dcl.typedef]. All declarations use C linkage and the same pointee.
extern "C" {
#include "channels.h"
}
static_assert(__is_same(decltype(input), Channel *));
static_assert(__is_same(decltype(errors), Endpoint *));
