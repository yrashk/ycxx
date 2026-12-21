// [dcl.array] and [dcl.init.aggr]. Count the partially initialized row.
int main() {
    int grid[][2] = {{1, 2}, {3}};
    if (sizeof grid != 4 * sizeof(int)) return 1;
    return grid[1][0] != 3 || grid[1][1];
}
