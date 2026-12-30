#include "api.h"

static int calls;

int populate(struct Row *src) {
    src->values[0] = 17;
    src->values[1] = -19;
    src->values[2] = 23;
    return 0;
}

int inspect(struct Row *dst, struct Row *src) {
    ++calls;
    if (dst == src || dst->before != 7 || dst->after != -13) return 1;
    if (dst->values[0] != 17 || dst->values[1] != -19 || dst->values[2] != 23) return 2;
    dst->values[1] = 31;
    src->after = 43;
    return src->values[1] != -19 || dst->after != -13;
}
