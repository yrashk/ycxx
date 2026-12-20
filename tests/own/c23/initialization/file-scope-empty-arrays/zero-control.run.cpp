// [dcl.init.aggr]. Repeat the bound here while #4173 tracks the omitted C++ bound.
extern unsigned int cells[4];
unsigned int cells[4] = {};
int slots[5] = {};

int main() {
    if (sizeof cells != 4 * sizeof(unsigned int)) return 1;
    if (cells[0] || cells[3] || slots[0] || slots[4]) return 2;
    cells[3] = 17;
    slots[4] = -5;
    if (cells[3] != 17 || slots[4] != -5) return 3;
    return 0;
}
