// N3096 6.7.10. Each sublist initializes one complete row.
int main(void) {
    const int m[2][2] = {{1}, {2, 3}};
    if (m[0][0] != 1 || m[0][1]) return 1;
    return m[1][0] != 2 || m[1][1] != 3;
}
