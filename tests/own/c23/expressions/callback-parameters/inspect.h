#include "api.h"

static int calls;
static int last;
int twice(int x) {
    ++calls;
    last = x;
    return x * 2;
}

int is_null(Transform fn) {
    return fn == 0;
}
