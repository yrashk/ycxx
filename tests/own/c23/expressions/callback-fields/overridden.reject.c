// N3096 6.5.16.1 and 6.7.10. A later valid clause cannot repair an incompatible callback.
// FLAGS: -pedantic-errors
#include "api.h"
int combine(int, int);
void setup(void)
{
    struct Action bad = {.step = combine, .step = advance};
}
//! error@7:34
