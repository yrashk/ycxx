// N3096 6.5.2.1 and 6.7.10. Omitted elements and rows stay within their own plane.
int main(void) {
    int cube[2][3][4] = {{{1, 2}, {3}}, {{4}, {}, {5, 6, 7, 8}}};
    if (sizeof cube != 24 * sizeof(int)) return 1;
    if (sizeof cube[1] != 12 * sizeof(int) || sizeof cube[1][2] != 4 * sizeof(int)) return 2;
    if (cube[0][0][1] != 2 || cube[0][0][2] || cube[0][1][0] != 3 || cube[0][2][3]) return 3;
    if (cube[1][0][0] != 4 || cube[1][1][1] || cube[1][2][3] != 8) return 4;
    cube[1][0][3] = 13;
    return cube[1][0][3] != 13 || cube[0][0][3] != 0;
}
