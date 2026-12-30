int main(void) {
    const struct Grid grid = {7, {{1, 2, 3, 4, 5}, {6, 7, 8, 60013, 10}}, {23, -29, 31}};
    if (select_cell(&grid, 1, 3)) return 1;
    if (local()) return 2;
    return calls != 4;
}
