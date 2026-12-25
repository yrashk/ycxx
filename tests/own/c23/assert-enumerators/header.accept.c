// N3096 6.2.1p7 and 6.7.11. The included declaration precedes the assertion.
#include "values.h"
#define CURRENT Width
static_assert(CURRENT - 12 < 0, "width exceeds range");
