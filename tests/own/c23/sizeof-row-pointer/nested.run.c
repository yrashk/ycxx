// N3096 6.5.3.4 and 6.7.6.2. Both dimensions belong to the referent.
int main(void) {
    const int grid[2][3] = {{1}, {2}};
    if (sizeof(const int (*)[2][3]) != sizeof &grid) return 1;
    return sizeof(const int *[2][3]) != 6 * sizeof(const int *);
}
