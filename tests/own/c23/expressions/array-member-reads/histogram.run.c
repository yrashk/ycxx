// N3096 6.3.2.1p3, 6.5.2.1p2-3, 6.5.2.3p4 and 6.5.6p8.
// PEER: provider.cpp
// EXIT: 0
#include "table.h"

int count(const struct Table *t, int row, int col, int *bins) {
    bins[t->codes[row++][col++]]++;
    if (row != 2 || col != 4) return 1;
    return t->weights[row] != -87;
}
