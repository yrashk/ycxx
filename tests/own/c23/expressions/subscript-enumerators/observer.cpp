extern "C" {
#include "api.h"
}

int main() {
    short cells[8] = {};
    store_masked(cells, 13, -19);
    if (cells[5] != -19 || cells[1] != 0) return 1;
    store_local(cells, 13, 29);
    if (cells[1] != 29 || cells[5] != -19) return 2;
    store_selected(cells, 11, 1);
    if (cells[3] != 71 || cells[0] != 12 || cells[6] != 0) return 3;
    store_selected(cells, 10, 0);
    if (cells[6] != 71 || cells[0] != 10 || cells[2] != 0) return 4;
    return cells[4] != 0 || cells[7] != 0 || cells[1] != 29 || cells[5] != -19;
}
