// N3096 6.5.3.4 and 6.5.6. The adjusted pointer advances by a complete row.
static int update(short rows[][3]) {
    if (sizeof *rows != 3 * sizeof(short)) return 1;
    if (&rows[2] - rows != 2) return 2;
    rows = rows + 1;
    rows[0][2] = 17;
    return rows[1][0] != 11;
}

int main(void) {
    short data[3][3] = {{1}, {2}, {11}};
    if (update(data)) return 1;
    return data[1][2] != 17 || data[0][2] || data[2][2];
}
