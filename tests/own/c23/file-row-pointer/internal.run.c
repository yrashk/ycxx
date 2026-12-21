// N3096 6.2.2 and 6.7.3. A const pointer permits changes to the row.
static int grid[2][3] = {{1}, {2, 3, 4}};
static int (*const start)[3] = grid;
extern int (*const start)[3];

int main(void) {
    start[0][2] = start[1][1];
    return grid[0][2] != 3 || grid[1][2] != 4;
}
