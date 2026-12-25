// N3096 6.7.10. Either call may run first. Each must complete before the other.
static int next(int *counter) {
    return ++*counter;
}

int main(void) {
    int n = 0;
    int pair[] = {next(&n), next(&n)};
    if (n != 2) return 1;
    if (pair[0] == 1 && pair[1] == 2) return 0;
    if (pair[0] == 2 && pair[1] == 1) return 0;
    return 2;
}
