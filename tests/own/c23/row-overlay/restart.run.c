// N3096 6.7.10. A braced initializer replaces the whole selected row.
static int grid[2][3] = {[0][2] = 8, [0] = {4}, {5}};

int main(void) {
    if (grid[0][0] != 4 || grid[0][1] || grid[0][2]) return 1;
    return grid[1][0] != 5 || grid[1][1] || grid[1][2];
}
