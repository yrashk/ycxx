// N3096 6.2.7 and 6.7.6.2. The explicit bound counts whole rows.
typedef int Row[2];
extern int cells[3][2];
Row cells[3] = {{1}, {2, 3}, {4, 5}};

int main(void) {
    if (sizeof cells != 3 * sizeof(Row) || sizeof cells[0] != 2 * sizeof(int)) return 1;
    cells[0][1] = cells[2][1];
    return cells[0][1] != 5 || cells[1][0] != 2;
}
