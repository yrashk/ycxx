#include "api.h"

int select_cell(const struct Grid *p, int row, int col) {
    const unsigned short *slot = &p->codes[row++][col++];
    if (row != 2 || col != 4) return 1;
    if (inspect(p, slot, &p->weights[1])) return 2;
    return ends(p, &p->codes[1][5], &p->weights[3]);
}

int local(void) {
    struct Grid grid = {};
    int index = 1;
    if (inspect(&grid, &grid.codes[1][3], &grid.weights[index++])) return 1;
    if (index != 2) return 2;
    return ends(&grid, &grid.codes[0][5], &grid.weights[3]);
}
