// N3096 6.6 and 6.7.10. A promoted union member also needs a constant initializer.
#include "records.h"
int source = 61;
struct Choice bad = {.alias = source};
//! error@4:31
