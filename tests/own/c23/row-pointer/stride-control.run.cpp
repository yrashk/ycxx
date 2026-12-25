// [dcl.array] and [expr.add]. Pointer arithmetic counts whole rows.
int main() {
    int m[2][3] = {{2, 3, 5}, {7, 11, 13}};
    int (*p)[3] = m;
    if (sizeof *p != 3 * sizeof(int)) return 1;
    p = p + 1;
    (*p)[0] = 17;
    return m[1][0] != 17 || m[0][0] != 2;
}
