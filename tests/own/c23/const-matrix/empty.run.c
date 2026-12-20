// N3096 6.7.10. Empty sublists consume a row and missing rows are zero-filled.
int main(void) {
    const unsigned short rows[4][2] = {{}, {9, 11}, {13}};
    if (rows[0][0] || rows[0][1]) return 1;
    if (rows[1][0] != 9 || rows[1][1] != 11) return 2;
    if (rows[2][0] != 13 || rows[2][1]) return 3;
    return rows[3][0] || rows[3][1];
}
