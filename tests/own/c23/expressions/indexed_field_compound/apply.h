#include "api.h"

void arithmetic(struct Table *p) {
    p->lane[0] += 7;
    p->lane[1] -= 9;
    p->lane[2] *= 3;
    p->lane[3] /= 7;
    p->lane[4] %= 11;
    p->grid[1][0] += 7;
    p->grid[1][1] -= 9;
    p->grid[1][2] *= 3;
    p->grid[1][3] /= 7;
    p->grid[1][4] %= 11;
}

void bits(struct Table *p, unsigned long shift) {
    p->lane[0] <<= shift;
    p->lane[1] >>= shift;
    p->lane[2] &= 15;
    p->lane[3] ^= 37;
    p->lane[4] |= 64;
    p->grid[0][0] <<= shift;
    p->grid[0][1] >>= shift;
    p->grid[0][2] &= 15;
    p->grid[0][3] ^= 37;
    p->grid[0][4] |= 64;
}

int adjust(struct Table *p, int row, int col, int delta) {
    p->lane[col++] -= delta;
    p->grid[row++][col++] ^= delta;
    return 10 * row + col;
}
