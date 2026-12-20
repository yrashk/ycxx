// N3096 6.3.2.3p3 and 6.6. The converted integer value determines nullness.
static int empty(const int *p) {
    return p == 3 * 4 - 12;
}

static int *absent(void) {
    return 4 - 4;
}

int main(void) {
    int value = 8;
    int *p = (unsigned int)-1 + 1U;
    if (!empty(p)) return 1;
    p = &value;
    if ((1U << 3) - 8U == p) return 2;
    p = (int)(7U % 7U);
    if (!empty(p)) return 3;
    if (!empty(5 ^ 5)) return 4;
    return absent() != !1;
}
