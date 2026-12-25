// N3096 6.5.2.1 and 6.7.10. Three dimensions preserve both inner boundaries.
int main(void) {
    static unsigned int data[2][3][2] = {{{1}, {2, 3}}, {{}, {5}, {7, 11}}};
    if (sizeof data != 12 * sizeof(unsigned int)) return 1;
    if (data[0][0][1] || data[0][1][1] != 3 || data[0][2][0]) return 2;
    if (data[1][0][1] || data[1][1][0] != 5 || data[1][2][1] != 11) return 3;
    data[0][2][1] = 13;
    return data[0][2][1] != 13 || data[1][0][0];
}
