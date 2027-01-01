// N3096 6.7.10. Only one member follows the last element.
// FLAGS: -pedantic-errors
#include "api.h"
int excess(void)
{
    struct Row row = {.a[2] = 83, 89, 97};
    return inspect(&row);
}
//! error@6:39
