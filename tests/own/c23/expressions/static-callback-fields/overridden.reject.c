// N3096 6.5.16.1 and 6.7.10. The replaced address still requires a compatible prototype.
// FLAGS: -pedantic-errors
#include "api.h"
int combine(int, int);
struct Handler bad = {.step = combine, .step = advance};
//! error@5:31
