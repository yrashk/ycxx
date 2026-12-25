// N3096 6.7.10. A braced clause at a row boundary consumes a whole row.
const int table[4][2] = {1, 2, {3}, 4, 5, {6}};

int main(void) {
    if (table[0][1] != 2 || table[1][0] != 3 || table[1][1]) return 1;
    if (table[2][0] != 4 || table[2][1] != 5) return 2;
    return table[3][0] != 6 || table[3][1];
}
