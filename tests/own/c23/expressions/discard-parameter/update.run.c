// N3096 6.3.2.2 and 6.5.17. Discard the increment's value and retain its effect.
static int next(int n) {
    return (void)++n, n;
}

int main(void) {
    if (next(41) != 42) return 1;
    return next(-1) != 0;
}
