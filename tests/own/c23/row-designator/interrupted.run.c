// N3096 6.7.10. The next outer designator interrupts an unbraced row.
static int table[4][3] = {1, 2, [2] = {7, 8}, 10};

int main(void) {
    if (table[0][0] != 1 || table[0][1] != 2 || table[0][2]) return 1;
    if (table[1][0] || table[1][1] || table[1][2]) return 2;
    if (table[2][0] != 7 || table[2][1] != 8 || table[2][2]) return 3;
    return table[3][0] != 10 || table[3][1] || table[3][2];
}
