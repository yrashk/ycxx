// N3096 6.6 and 6.7.10. The parameter cannot initialize static storage.
#include "api.h"
int bad(int n)
{
    static struct Pair state = {.b = n};
    return inspect_first(&state);
}
//! error@5:38
