// N3096 6.7.10. Flat initialization crosses both row and plane boundaries.
static int cube[2][2][3] = {1, 2, 3, 4, 5, 6, 7, 8};

int main(void) {
    if (cube[0][0][2] != 3 || cube[0][1][0] != 4 || cube[0][1][2] != 6) return 1;
    if (cube[1][0][0] != 7 || cube[1][0][1] != 8 || cube[1][0][2]) return 2;
    return cube[1][1][0] || cube[1][1][2];
}
