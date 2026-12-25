// N3096 6.7.10. The last clause for key wins and the positional successor sets flags.
// PEER: replacement.c
// EXIT: 0
#include "entry.h"
struct Entry updated = {.key = 1, .stamp = 5UL, .key = -3, 4U};
