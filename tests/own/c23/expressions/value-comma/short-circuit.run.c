// N3220 6.5.14-15 and 6.5.18. A skipped right operand discards both calls.
static int advance(int *p) {
    p[0] += 1;
    return p[0];
}

static int test(int flag, int *p) {
    return flag && (advance(p), advance(p));
}

int main(void) {
    int count[] = {0};
    if (test(0, count) != 0)
        return 1;
    if (test(1, count) != 1)
        return 2;
    if (count[0] != 2)
        return 3;
    return 0;
}
