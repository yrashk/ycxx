// N3096 6.7.10. An empty row consumes its position and omitted rows are zero-filled.
static int step(void) {
    static short rows[4][3] = {{2, 3}, {}, {5}};
    if (rows[0][0] != 2 || rows[0][1] != 3 || rows[0][2]) return -1;
    if (rows[1][0] || rows[1][1] || rows[1][2]) return -2;
    if (rows[2][1] || rows[2][2] || rows[3][0] || rows[3][2]) return -3;
    return rows[2][0]++;
}

int main(void) {
    if (step() != 5) return 1;
    return step() != 6;
}
