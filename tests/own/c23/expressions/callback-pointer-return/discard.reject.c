// N3096 6.5.2.2 and 6.5.16.1. The callback requires a writable context.
#include "returns.h"
void *discard(const struct AllocationState *state, const void *context) {
    return state->allocate(context, 1, sizeof(AllocationUnit)); //! error:28
}
