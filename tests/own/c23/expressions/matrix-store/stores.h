#include "api.h"

void place(struct Tile *tile, int row, int col) {
    tile->cells[row][col] = (unsigned char)col;
}

int replace(struct Tile *tile, int row, int col, int value) {
    tile->cells[--row][col++] = (unsigned char)value;
    return row * 10 + col;
}

int add(struct Tile *tile, int row, int col, int delta) {
    tile->cells[row++][--col] += delta;
    return row * 10 + col;
}
