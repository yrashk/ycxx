// N3096 6.5.6 and 6.5.8. Compare and subtract addresses within one matrix.
int main(void) {
    short m[3][2] = {{2, 3}, {5, 7}, {11, 13}};
    if (&m[2] - &m[0] != 2 || &m[0] - &m[1] != -1) return 1;
    if (&m[1] <= &m[0] || &m[0] + 2 != &m[2]) return 2;
    if (sizeof *(&m) != 6 * sizeof(short)) return 3;
    return (*(&m[0] + 1))[1] != 7;
}
