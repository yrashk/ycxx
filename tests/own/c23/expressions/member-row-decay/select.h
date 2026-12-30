#include "matrix.h"

int select_row(struct Board *board) {
    short *p;
    p = board->cells[board->active];
    return write_back(board, p);
}

int read_row(const struct Board *board) {
    const short *p;
    p = board->cells[board->active];
    return inspect(board, p);
}

int map_row(Map *map) {
    const int *p;
    p = map->cells[map->active];
    return inspect_map(map, p);
}
