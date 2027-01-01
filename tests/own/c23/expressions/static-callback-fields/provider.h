#include "api.h"

static int retreat(int n) { return n - 17; }

struct Handler direct = {.step = advance, 11, .tag = 23};
struct Handler omitted = {.bias = 31};
struct Handler empty = {.step = nullptr, .tag = 7};
struct Handler cleared = {.step = advance, .bias = 19, .step = 0};
struct Handler replaced = {.step = advance, .tag = -3, .step = &retreat, 29};
