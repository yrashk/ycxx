extern "C" {
#include "api.h"
}

int main() {
    Table t{13, {31, 3, 103, 99, 29}, {{129, 202, 67, 11, 17}, {251, 3, 103, 99, 29}}, 41};
    arithmetic(&t);
    const unsigned int words[] = {38, 0u - 6u, 309, 14, 7};
    const unsigned char bytes[] = {2, 250, 53, 14, 7};
    for (int i = 0; i < 5; ++i)
        if (t.lane[i] != words[i] || t.grid[1][i] != bytes[i]) return 1;

    bits(&t, 2);
    const unsigned int shifted[] = {152, (0u - 6u) >> 2, 5, 43, 71};
    const unsigned char masked[] = {4, 50, 3, 46, 81};
    for (int i = 0; i < 5; ++i)
        if (t.lane[i] != shifted[i] || t.grid[0][i] != masked[i] || t.grid[1][i] != bytes[i]) return 2;
    if (adjust(&t, 1, 2, 3) != 24) return 3;
    if (t.lane[2] != 2 || t.grid[1][3] != 13) return 4;
    return t.before != 13 || t.after != 41;
}
