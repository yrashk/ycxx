#include "cell.h"

int exercise(int i) {
    struct Cell cells[3] = {};
    struct Cell spare[3] = {};
    if (inspect(cells, &cells[i], i)) return 1;
    if (cells[i].key != 39) return 2;
    cells[i].key = -7;
    if (inspect(spare, &spare[i], i)) return 3;
    return cells[i].key != -7;
}
