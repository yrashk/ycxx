extern "C" {
#include "matrix.h"
}

static int visits;

extern "C" int write_back(Board *board, short *p) {
    ++visits;
    if (p != &board->cells[board->active][0]) return 1;
    p[4] = -317;
    return 0;
}

extern "C" int inspect(const Board *board, const short *p) {
    ++visits;
    return p != &board->cells[board->active][0] || p[4] != -317;
}

extern "C" int inspect_map(Map *map, const int *p) {
    ++visits;
    return p != &map->cells[map->active][0] || p[2] != 91;
}

int main() {
    Board board = {2, {}, 37};
    if (select_row(&board) || board.cells[2][4] != -317 || visits != 1) return 1;
    if (read_row(&board) || visits != 2 || board.active != 2) return 2;
    board.active = 0;
    if (select_row(&board) || board.cells[0][4] != -317 || visits != 3) return 3;
    if (board.cells[1][4] != 0 || board.guard != 37) return 4;
    Map map = {17, {{}, {}, {}, {1, 2, 91}}, 3};
    if (map_row(&map) || visits != 4 || map.active != 3) return 5;
    return 0;
}
