// N3096 6.5.15 and 6.5.17. Finish the selected update before reading the result.
static void twice(int *p) {
    *p *= 2;
}

static int compute(int flag, int *p) {
    return (flag ? ((void)++*p, twice(p)) : (void)++*p), *p;
}

int main(void) {
    int n = 3;
    if (compute(1, &n) != 8 || n != 8) return 1;
    return compute(0, &n) != 9 || n != 9;
}
