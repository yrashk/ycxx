// N3096 6.2.4 and 6.7.10. Positional continuation extends a static matrix.
static int step(void) {
    static int cells[][2] = {[1] = {3}, {4}};
    if (sizeof cells != 3 * sizeof cells[0]) return -1;
    cells[2][1] += cells[1][0];
    return cells[2][0] + cells[2][1];
}

int main(void) {
    if (step() != 7) return 1;
    return step() != 10;
}
