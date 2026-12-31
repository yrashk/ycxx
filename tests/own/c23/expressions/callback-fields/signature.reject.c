// N3096 6.5.16.1 and 6.7.10. Conversion preserves the function parameter count.
// FLAGS: -pedantic-errors
#include "api.h"
int combine(int, int);
void setup(void)
{
    struct Action bad = {.step = combine};
}
//! error@7:34
