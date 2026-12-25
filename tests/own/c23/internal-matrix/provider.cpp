// [dcl.link]. Export a different matrix with the same spelling.
extern "C" {
int grid[2][3] = {{11}, {2, 3, 13}};

int outside() {
    return grid[1][2];
}
}
