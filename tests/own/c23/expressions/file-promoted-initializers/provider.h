#include "records.h"

struct Range onward = {.low = 5, 7, 11};
struct Range revised = {13, .high = 17, .low = 19, .high = 23, .tail = 29};
struct Range sparse = {.high = 31};
struct Choice alternate = {.value = 37, .alias = 41, 43};
struct Choice restored = {47, .alias = 53, .value = 59};
