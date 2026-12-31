// N3096 6.6 and 6.7.10. A parameter cannot designate an element.
#include "api.h"
int bad(int index)
{
    struct Batch result = {11, {[index] = 19}, 17};
    return inspect_batch(&result);
}
//! error@5:34
