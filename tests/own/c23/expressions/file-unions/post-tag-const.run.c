// N3096 6.7.3, 6.7.10 and 6.9.2. The qualifier follows the union specifier.
// PEER: const-observer.c
// EXIT: 0
#include "api.h"

union Count const value = {1031};
union Count const named = {.value = -43};
