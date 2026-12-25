// N3096 6.7.10. One update inside a braced element supplies exactly one value.
static int next(int *n) {
    return ++*n;
}

int main(void) {
    int n = 2;
    int row[] = {{next(&n),}, {}, {(n = 7, n + 1)},};
    if (sizeof row != 3 * sizeof(int) || row[1] || row[2] != 8) return 1;
    if (n == 7 && row[0] == 3) return 0;
    return n != 8 || row[0] != 8;
}
