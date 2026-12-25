// N3096 6.2.1. The bound sees the outer name until the full declarator ends.
int main(void) {
    int row[2] = {5, 7};
    {
        int ((row))[sizeof row / sizeof(int) + 1] = {11, 13, 17};
        if (sizeof row != 3 * sizeof(int) || row[2] != 17) return 1;
    }
    return sizeof row != 2 * sizeof(int) || row[1] != 7;
}
