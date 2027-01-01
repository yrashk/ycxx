#include "api.h"

union Gauge narrowed = {1027, .byte = -3,};
Gauge restored = {.byte = 47, .full = 2053};
union Scale widened = {.small = 17, .large = 4099};
union Pair first = {.left = 61};
Pair second = {.right = 61};
Pair revised = {.right = 67, .right = 71};
