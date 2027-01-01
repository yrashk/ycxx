// N3096 6.5.16.1 and 6.7.10. An address constant still needs a compatible prototype.
// FLAGS: -pedantic-errors
#include "api.h"
int combine(int, int);
struct Handler bad = {.step = combine};
//! error@5:31
