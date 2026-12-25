// N3096 6.6 and 6.7.10. The inner index and its successor stay in one row.
const int grid[3][4] = {[2] = {9}, [1 - 1] = {[1 + 1] = 5, 6}, {7}};

int main(void) {
    if (grid[0][0] || grid[0][1] || grid[0][2] != 5 || grid[0][3] != 6) return 1;
    return grid[1][0] != 7 || grid[1][1] || grid[2][0] != 9;
}
