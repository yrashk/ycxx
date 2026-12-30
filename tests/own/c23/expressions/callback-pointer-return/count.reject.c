// N3096 6.5.2.2 and 6.5.16.1. A pointer cannot supply the integer count.
#include "returns.h"
void *misplaced(void *context, int *count) {
    return record_direct_allocate(context, count, sizeof(AllocationUnit)); //! error:44
}
