// N3096 6.7.10. Partial rows zero-fill independently of the remaining rows.
int main(void) {
    unsigned int m[4][2] = {{7}, {}, {11, 13},};
    int blank[2][3] = {};
    if (m[0][0] != 7 || m[0][1] || m[1][0] || m[1][1]) return 1;
    if (m[2][0] != 11 || m[2][1] != 13 || m[3][0] || m[3][1]) return 2;
    return blank[0][0] != 0 || blank[1][2] != 0;
}
