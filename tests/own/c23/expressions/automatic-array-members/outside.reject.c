// N3096 6.7.10. The index equals the element count.
#include "api.h"
int outside(void)
{
    struct Batch result = {11, {[4] = 13}, 17};
    return inspect_batch(&result);
}
//! error@5:34
