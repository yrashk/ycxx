// N3096 6.2.4 and 6.7.10. The selected row and its zero padding persist.
static int step(void) {
    static int rows[3][2] = {[1] = {4}, [2] = {[1] = 3}};
    rows[1][1] += rows[2][1];
    return rows[1][0] + rows[1][1];
}

int main(void) {
    if (step() != 7) return 1;
    return step() != 10;
}
