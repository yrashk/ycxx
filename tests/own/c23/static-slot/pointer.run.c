// N3096 6.2.4 and 6.6. Keep the address of the slot across changes to its value.
static int step(void) {
    static int left = 3, right = 7;
    static int *slot = &left;
    static int **link = &slot;
    int prior = **link;
    *link = &right;
    *slot += 2;
    return prior;
}

int main(void) {
    if (step() != 3) return 1;
    if (step() != 9) return 2;
    return step() != 11;
}
