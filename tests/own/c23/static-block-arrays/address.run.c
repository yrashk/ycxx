// N3096 6.2.4 and 6.3.2.1. The saved pointers remain valid after return.
static long long *slots(void) {
    static long long data[3] = {-5, 8};
    return data;
}

static const unsigned long long *weights(void) {
    static const unsigned long long data[2] = {1ULL << 40, 6};
    return data;
}

int main(void) {
    long long *p = slots();
    const unsigned long long *q = weights();
    if (p[0] != -5 || p[1] != 8 || p[2] != 0) return 1;
    if (q[0] != 1ULL << 40 || q[1] != 6) return 2;
    p[2] = -19;
    if (p != slots() || q != weights()) return 3;
    return slots()[2] != -19;
}
