#include "row.h"

int exercise(void) {
    for (int i = 0; i < 2; ++i) {
        struct Row inferred[] = {{4, 7}, {-3, 11}, {}, {4, 13,},};
        struct Row fixed[5] = {{-5}, {7, 23}, {9},};
        if (inspect(inferred, fixed)) return 1;
        if (inferred[3].id != 53 || fixed[4].key != -41) return 2;
    }
    return 0;
}
