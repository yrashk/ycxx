// N3096 6.7.6.2. Keep both written dimensions outside the aliased one.
int main(void) {
    typedef short Row[2];
    Row cube[2][3] = {{{1}, {2}, {3}}, {{4}, {5}, {6, 7}}};
    if (sizeof cube[0] != 3 * sizeof(Row)) return 1;
    cube[1][0][1] = cube[0][2][0];
    return cube[1][0][1] != 3 || cube[1][2][1] != 7;
}
