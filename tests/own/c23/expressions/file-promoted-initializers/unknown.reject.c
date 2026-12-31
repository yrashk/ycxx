// N3096 6.7.2.1 and 6.7.10. The anonymous structure does not declare extra.
#include "records.h"
struct Range bad = {.extra = 67};
//! error@3:22
