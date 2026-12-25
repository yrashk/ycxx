// N3096 6.7.6.2-3. The minimum counts rows and each step spans a complete row.
static int read_last(const short rows[static 2][3]) {
    if (sizeof *rows != 3 * sizeof(short)) return -1;
    rows = rows + 1;
    return rows[0][2];
}

int main(void) {
    const short matrix[2][3] = {{2}, {3, 5, 7}};
    return read_last(matrix) != 7;
}
