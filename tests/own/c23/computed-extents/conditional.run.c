// N3096 6.5.15 and 6.6. Neither skipped division is evaluated.
int main(void) {
    int a[1 ? 2 + 1 : 1 / 0] = {1, 2, 3};
    int b[0 ? 1 / 0 : 1 + 1] = {4};
    if (sizeof a != 3 * sizeof(int) || sizeof b != 2 * sizeof(int)) return 1;
    return a[2] != 3 || b[0] != 4 || b[1] != 0;
}
