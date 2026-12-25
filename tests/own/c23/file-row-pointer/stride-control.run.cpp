// [dcl.array] and [expr.add]. Reassign a namespace-scope row pointer.
int grid[2][2] = {{2, 3}, {5, 7}};
int (*p)[2] = grid;

int main() {
    p = p + 1;
    p[0][1] = 11;
    return grid[1][1] != 11 || grid[0][1] != 3;
}
