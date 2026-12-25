// N3096 6.5.17. The inner comma sequences the call before the read in one argument.
static void increment(int *p) {
    ++*p;
}

static int combine(int a, int b) {
    return a * 10 + b;
}

int main(void) {
    int n = 2;
    int first = combine((((increment(&n))), n), 7);
    if (first != 37 || n != 3) return 1;
    int second = combine(5, ((((void)++n)), n));
    return second != 54 || n != 4;
}
