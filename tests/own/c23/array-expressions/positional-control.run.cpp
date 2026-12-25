// [dcl.init.aggr]. Each entry initializes its own element on each call.
static int check(int n) {
    int row[3] = {n, n + 2};
    return row[0] != n || row[1] != n + 2 || row[2] != 0;
}

int main() {
    if (check(-5)) return 1;
    return check(7);
}
