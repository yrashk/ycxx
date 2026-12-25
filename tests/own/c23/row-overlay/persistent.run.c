// N3096 6.2.4 and 6.7.10. Overwrite a single element, retaining its neighbors.
static int step(void) {
    static int rows[2][3] = {{1, 2, 3}, [0][1] = 8, [1][2] = 5};
    rows[0][1] += rows[1][2];
    return rows[0][0] + rows[0][1] + rows[0][2];
}

int main(void) {
    if (step() != 17) return 1;
    return step() != 22;
}
