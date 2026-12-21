// N3096 6.7.10. The greatest initialized index includes the positional successor.
int main(void) {
    int a[] = {[2] = {7}, {11}, [0] = {3}};
    if (sizeof a != 4 * sizeof(int)) return 1;
    return a[0] != 3 || a[1] || a[2] != 7 || a[3] != 11;
}
