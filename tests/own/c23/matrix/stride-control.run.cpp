// [expr.add], [dcl.init.aggr]. The second row has a zero-filled tail.
int main() {
    int m[2][3] = {{1, 2, 3}, {4}};
    if ((m + 2) - m != 2 || m[1][2]) return 1;
    int *row = m[1];
    row[2] = 17;
    return m[1][2] != 17 || m[0][2] != 3;
}
