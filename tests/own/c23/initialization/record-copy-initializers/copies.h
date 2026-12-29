#include "row.h"

int snapshot(struct Row *rows, const struct Row *p, int i) {
    struct Row row = p[i++];
    struct Row saved = row;
    row.key = -41;
    rows[0] = row;
    rows[1] = saved;
    return i;
}

void shift(struct Row *rows, int count) {
    for (int i = 1; i < count; ++i) {
        struct Row row = rows[i];
        int j = i - 1;
        rows[j] = row;
    }
}
