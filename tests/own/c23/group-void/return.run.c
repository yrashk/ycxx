// N3096 6.5.17. A discarded group can end in void before the value-producing comma.
static void twice(int *p) {
    *p *= 2;
}

static int calculate(int *p) {
    return (((void)++*p), (twice(p))), *p + 1;
}

int main(void) {
    int n = 3;
    if (calculate(&n) != 9) return 1;
    return n != 8;
}
