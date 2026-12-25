// N3096 6.3.2.1 and 6.5.3.2. Grouping preserves the whole array lvalue.
int main(void) {
    int a[3] = {2, 3, 5};
    if (sizeof *(&a) != sizeof a || sizeof *(&((a))) != 3 * sizeof(int)) return 1;
    (*(&((a))))[1] = 11;
    return a[0] != 2 || a[1] != 11 || a[2] != 5;
}
