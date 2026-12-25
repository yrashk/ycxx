// N3096 6.5.6. Subtraction counts rows and one-past is never dereferenced.
int main(void) {
    static long rows[3][2] = {{2, 3}, {5, 7}, {11, 13}};
    if (&rows[2] - &rows[0] != 2 || rows + 3 - rows != 3) return 1;
    if (sizeof *rows != 2 * sizeof(long)) return 2;
    (*(rows + 1))[0] = 17;
    return rows[0][0] != 2 || rows[1][0] != 17 || rows[2][0] != 11;
}
