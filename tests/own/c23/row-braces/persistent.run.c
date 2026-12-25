// N3096 6.2.4 and 6.7.10. An implicit zero in a static row is initialized once.
static int next(void) {
    static short rows[3][2] = {{1}, 2, 3, 4};
    rows[2][1] += rows[1][1];
    return rows[0][1] + rows[2][1];
}

int main(void) {
    if (next() != 3) return 1;
    return next() != 6;
}
