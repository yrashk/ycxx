// N3096 6.3.2.1 and 6.7.6.3. Each call converts just the outer array.
static int sum(const int row[3]) {
    return row[0] + row[1] + row[2];
}

static int inspect(const int rows[][3]) {
    if (sizeof *rows != 3 * sizeof(int)) return 1;
    if (sum(rows[0]) != 5 || sum(rows[1]) != 23) return 2;
    return 0;
}

int main(void) {
    const int rows[2][3] = {{2, 3}, {5, 7, 11}};
    if (sum(rows[1]) != 23) return 1;
    return inspect(rows);
}
