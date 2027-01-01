#include "api.h"

union Count cleared = {};
union Count signed_count = {-37};
typedef union Count CountAlias;
CountAlias selected = {.value = 19};
union Count revised = {.value = 23, .value = 29};
union Byte compact = {.code = -2};
