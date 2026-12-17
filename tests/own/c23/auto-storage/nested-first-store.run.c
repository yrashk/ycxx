// N3096 6.2.4p6 and 6.8.5.3p1. The inner initializer runs even on its zero-trip pass.
static int count(int rows) {
    int total = 0;
    int i;
    for (i = 0; i < rows; ++i) {
        int j;
        for (j = 2; j < i + 2; ++j)
            total += j;
        total += j;
    }
    return total + i;
}

int main(void) {
    if (count(0) != 0)
        return 1;
    // Row sums are 2, 5 and 9. The final outer index is 3.
    if (count(3) != 19)
        return 2;
    return 0;
}
