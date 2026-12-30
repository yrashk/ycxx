// N3096 6.5.2.2p2. The callback takes only three arguments.
#include "returns.h"
void *extra(const struct AllocationState *state, unsigned long scale) {
    return state->allocate(state->context, 1, sizeof(AllocationUnit), scale);
}
//! error[ycxx]@4:71
//! error[gcc]@4:12
//! error[clang]@4:71
