// N3096 6.4.5 and 6.7.10. Each string initializes only its own row.
int main(void) {
    static char m[3][3] = {{"abc"}, {"d"}};
    if (m[0][0] != 'a' || m[0][1] != 'b' || m[0][2] != 'c') return 1;
    if (m[1][0] != 'd' || m[1][1] || m[1][2]) return 2;
    return m[2][0] || m[2][1] || m[2][2];
}
