#include "api.h"

int advance(struct Board *p, int i) {
    return p->lane[i]++;
}

int retreat(struct Board *p, int i) {
    return --p->lane[i];
}

int raise_cell(struct Board *p, int row, int col) {
    return ++p->grid[row][col];
}

int lower_cell(struct Board *p, int row, int col) {
    return p->grid[row][col]--;
}

int step(struct Board *p, int row, int col) {
    ++p->lane[col++];
    p->grid[row++][col++]--;
    return 10 * row + col;
}
