// N3096 6.7.10. Each call initializes one element. Either call can run first.
static int take(int *n) {
    return ++*n;
}

int main(void) {
    int n = 0;
    int m[2][2] = {{take(&n)}, {take(&n), 9}};
    if (n != 2 || m[0][1] || m[1][1] != 9) return 1;
    if (m[0][0] == 1 && m[1][0] == 2) return 0;
    if (m[0][0] == 2 && m[1][0] == 1) return 0;
    return 2;
}
