// PEER: provider.cpp
// N3096 6.2.2 and 6.2.7. Both extern declarations retain internal linkage.
static int grid[2][3];
extern int grid[2][1 + 2];
static int grid[2][3] = {{2}, {3, 5, 7}};
extern int grid[2][3];
int outside(void);

int main(void) {
    if (grid[1][2] != 7 || outside() != 13) return 1;
    grid[1][2] = 17;
    return outside() != 13 || grid[1][2] != 17;
}
