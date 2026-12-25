// N3096 6.5.2.1 and 6.7.6.2. Subscripts preserve every nested dimension.
int main(void) {
    const short cube[2][2][3] = {{{1}, {}}, {{2, 3}, {5, 7, 11}}};
    if (sizeof cube != 12 * sizeof(short)) return 1;
    if (cube[0][0][0] != 1 || cube[0][1][2]) return 2;
    if (cube[1][0][1] != 3 || cube[1][0][2]) return 3;
    return cube[1][1][2] != 11;
}
