#include "api.h"

int fill(int i) {
    Entry fixed[4] = {{3, -7}, {11}};
    Bin inferred[] = {{-13, 17}, {}, {19, 23}}, *selected = &inferred[i];
    Bucket empty[2] = {};
    if (inspect(fixed, inferred, selected, empty)) return 1;
    if (fixed[3].count != 29 || inferred[i].code != -31) return 2;
    return empty[1].count != 37;
}
