// N3096 6.7.10. A fifth inner clause cannot initialize the outer trailing field.
// FLAGS: -pedantic-errors
#include "api.h"
int excess(void)
{
    struct Batch result = {11, {[3] = 5, 7}, 17};
    return inspect_batch(&result);
}
//! error@6:42
