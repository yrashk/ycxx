// N3096 6.7.6.1-3. Pointer arithmetic advances by an entire plane.
int edit(int (*p)[2][3]) {
    if (sizeof *p != 6 * sizeof(int)) return -1;
    p[1][0][2] = 17;
    return p[0][1][2];
}

int main(void) {
    int cube[2][2][3] = {{{1}, {2, 3, 4}}, {{5}, {6}}};
    if (edit(cube) != 4) return 1;
    return cube[1][0][2] != 17 || cube[1][1][0] != 6;
}
