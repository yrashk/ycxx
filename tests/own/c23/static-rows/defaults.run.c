// N3096 6.2.4 and 6.7.10. Uninitialized static storage starts at zero once.
static int step(void) {
    static int omitted[2][3];
    static int empty[2][3] = {};
    int previous = omitted[0][2] + empty[1][0];
    omitted[0][2] += 2;
    empty[1][0] += 3;
    if (omitted[1][0] || empty[0][2]) return -1;
    return previous;
}

int main(void) {
    if (step() != 0) return 1;
    if (step() != 5) return 2;
    return step() != 10;
}
