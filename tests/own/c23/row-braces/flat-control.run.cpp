// [dcl.init.aggr]. Fill a complete row before starting the next.
int main() {
    int rows[2][3] = {1, 2, 3, 4};
    if (rows[0][2] != 3 || rows[1][0] != 4) return 1;
    return rows[1][1] || rows[1][2];
}
