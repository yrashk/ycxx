// N3096 6.7.10. Row braces contain a separate initializer for each scalar.
int main(void) {
    int rows[2][2] = {{{1}, {}}, {{3,}, {5}}};
    if (rows[0][0] != 1 || rows[0][1]) return 1;
    return rows[1][0] != 3 || rows[1][1] != 5;
}
