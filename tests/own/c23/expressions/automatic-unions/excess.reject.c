// N3096 6.7.10. Two positional values cannot initialize a single union.
// FLAGS: -pedantic-errors
#include "api.h"
int excess(void)
{
    union Count item = {19, 23};
    return inspect_count(&item);
}
//! error@6:29
