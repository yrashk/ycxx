// N3096 6.6 and 6.7.10. The selected field requires a constant initializer.
#include "api.h"
int source = 11;
struct Sample *bad = &(Reading){.value = source};
//! error@4:42
