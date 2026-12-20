// N3096 6.5.6. Pointer differences count whole rows, including at the one-past position.
int main(void) {
    short m[3][2] = {{1, 2}, {3, 4}, {5, 6}};
    if ((m + 3) - m != 3 || m - (m + 2) != -2) return 1;
    if (sizeof *m != 2 * sizeof(short)) return 2;
    if (*(*(m + 2) + 1) != 6) return 3;
    (*(m + 1))[0] = 19;
    return m[1][0] != 19 || m[0][1] != 2 || m[2][0] != 5;
}
