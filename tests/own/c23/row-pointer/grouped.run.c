// N3096 6.7.6.1-2. The parentheses bind the pointer inside the row declarator.
int main(void) {
    int a[2] = {3, 7}, (*p)[2] = &a;
    if (sizeof *p != sizeof a || (*p)[1] != 7) return 1;
    (*p)[0] = 11;
    return a[0] != 11 || p != &a;
}
