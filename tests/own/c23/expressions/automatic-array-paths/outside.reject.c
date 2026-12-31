// N3096 6.7.10. Replacing the array cannot make the earlier index valid.
#include "api.h"
int outside(void)
{
    struct Row row = {.a[3] = 71, .a = {73}};
    return inspect(&row);
}
//! error@5:26
