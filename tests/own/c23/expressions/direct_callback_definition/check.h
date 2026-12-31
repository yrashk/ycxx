#include "api.h"

static int calls;
static int last;

int observe(int value) {
    ++calls;
    last = value;
    return value * 3 - 1;
}
