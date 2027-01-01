// N3096 6.5.16.1, 6.7.10. Check the function type even for a superseded initializer.
// FLAGS: -pedantic-errors
#include "api.h"
int wrong(int, int);
Hook slots[2] = {wrong, [0] = imported};
//! error@5:18
