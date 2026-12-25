// N3096 6.7.10. A partial first row leaves a zero before the next row.
static int m[2][2] = {{1}, {2, 3}};

int main(void) {
    if (m[0][0] != 1 || m[0][1] || m[1][0] != 2 || m[1][1] != 3) return 1;
    m[0][1] = 11;
    return m[0][1] != 11 || m[1][0] != 2;
}
