// [dcl.init.aggr] and [stmt.dcl]. A partially initialized matrix retains a write.
static int step() {
    static int rows[2][3] = {{2}, {3, 5}};
    if (rows[0][1] || rows[1][2]) return -1;
    return rows[1][1]++;
}

int main() {
    if (step() != 5) return 1;
    return step() != 6;
}
