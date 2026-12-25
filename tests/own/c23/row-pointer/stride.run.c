// N3096 6.3.2.1 and 6.5.6. Advance one whole row, then assign a new row address.
int main(void) {
    int m[2][3] = {{2, 3, 5}, {7, 11, 13}}, (*q)[3] = m;
    if (q[1][2] != 13 || sizeof *q != 3 * sizeof(int)) return 1;
    q = q + 1;
    if (q - m != 1 || (*q)[0] != 7) return 2;
    q[0][1] = 17;
    q = &m[0];
    return m[1][1] != 17 || (*q)[1] != 3;
}
