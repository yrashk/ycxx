// N3096 6.7.2.1p20, 6.7.10 and 6.9.2. Initialize only the fixed fields.
// PEER: observer.c
// EXIT: 0
#include "report.h"

struct Report pending;
struct Report blank = {};
struct Report ordered = {37, 61};
struct Report named = {.count = 79};
struct Report revised = {.count = 11, .id = 83, 97};
