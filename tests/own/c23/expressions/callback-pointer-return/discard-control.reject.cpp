// [expr.call] and [conv.qual]. Passing the context cannot remove const.
extern "C" {
#include "returns.h"
}
void *discard(const AllocationState *state, const void *context) {
    return state->allocate(context, 1, sizeof(AllocationUnit)); //! error
}
