// N3096 6.5.2.1 and 6.7.6.2. A plane contains three complete rows.
static long cells[2][3][2] = {{{1}, {2, 3}}, {{}, {5}, {7, 11}}};

int main(void) {
    if (sizeof cells[0] != 6 * sizeof(long) || sizeof cells != 12 * sizeof(long)) return 1;
    if (cells[0][1][1] != 3 || cells[0][2][1] || cells[1][0][0]) return 2;
    cells[1][1][1] = 17;
    return cells[1][1][1] != 17 || cells[1][2][0] != 7 || cells[1][2][1] != 11;
}
