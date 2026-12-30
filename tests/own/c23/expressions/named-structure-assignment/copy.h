#include "api.h"

int copy_rows(void) {
    struct Row dst = {};
    struct Row src = {7, {}, -13};
    if (populate(&src)) return 1;
    dst = src;
    dst = dst;
    if (inspect(&dst, &src)) return 2;
    src = dst;
    dst.before = 37;
    return src.before != 7 || src.values[1] != 31 || src.after != -13;
}
