// [expr.cast] and [expr.comma]. A discarded call still updates its argument.
static int next(int *p) {
    return (void)++*p, *p;
}

int main() {
    int n = 40;
    (void)next(&n);
    if (n != 41) return 1;
    return next(&n) != 42;
}
