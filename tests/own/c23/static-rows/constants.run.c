// N3096 6.6 and 6.7.3. A local array contributes only its size to the constants.
static int read_cell(const int rows[][3]) {
    return rows[1][2];
}

int main(void) {
    char width[3];
    static const int rows[2][1 + 2] = {{2 * 3, -5, 7}, {11, 1 << 3, sizeof width}};
    if (rows[0][0] != 6 || rows[0][1] != -5 || rows[0][2] != 7) return 1;
    if (rows[1][0] != 11 || rows[1][1] != 8) return 2;
    return read_cell(rows) != 3;
}
