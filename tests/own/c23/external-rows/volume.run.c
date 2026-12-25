// N3096 6.7.10. Partial rows and planes receive independent zero padding.
extern const long cube[2][2][3];
const long cube[2][2][3] = {{{2, 4}}, {{6}, {8, 10, 12}}};

int main(void) {
    if (sizeof cube[0] != 6 * sizeof(long)) return 1;
    if (cube[0][0][2] || cube[0][1][1] || cube[1][0][1]) return 2;
    return cube[1][0][0] != 6 || cube[1][1][2] != 12;
}
