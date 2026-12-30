#include "table.h"

extern "C" int count(const Table *, int, int, int *);

int main() {
    const Table t = {71, {{1, 2, 3, 4, 5}, {6, 7, 8, 233, 10}}, {21, 32, -87}};
    int bins[256] = {};
    bins[233] = 11;
    if (count(&t, 1, 3, bins)) return 1;
    if (bins[233] != 12) return 2;
    for (int i = 0; i < 256; ++i)
        if (i != 233 && bins[i]) return 3;
    return 0;
}
