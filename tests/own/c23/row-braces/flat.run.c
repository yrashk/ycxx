// N3096 6.7.10. Scalar clauses fill complete rows before a partial tail.
int main(void) {
    int grid[2][3] = {1, 2, 3, 4, 5};
    if (grid[0][0] != 1 || grid[0][1] != 2 || grid[0][2] != 3) return 1;
    return grid[1][0] != 4 || grid[1][1] != 5 || grid[1][2];
}
