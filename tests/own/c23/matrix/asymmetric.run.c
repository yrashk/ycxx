// N3096 6.3.2.1 and 6.5.2.1. The selected row converts to a pointer to its first integer.
static void change(int *row) {
    row[0] = 23;
    row[2] += 7;
}

int main(void) {
    int m[2][3] = {{1, 2, 3}, {4, 5, 6}};
    change(m[1]);
    if (m[0][0] != 1 || m[0][1] != 2 || m[0][2] != 3) return 1;
    if (m[1][0] != 23 || m[1][1] != 5 || m[1][2] != 13) return 2;
    return 2[1[m]] != 13 || 0[m][1] != 2;
}
