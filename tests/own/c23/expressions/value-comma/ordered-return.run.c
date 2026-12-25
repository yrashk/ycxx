// N3220 6.5.18p2. Each call sees the preceding change before returning its own digit.
static int append(int *p, int digit) {
    p[0] = p[0] * 10 + digit;
    return digit;
}

static int record(int *p) {
    return append(p, 1), append(p, 2), append(p, 3);
}

int main(void) {
    int trace[] = {0};
    if (record(trace) != 3)
        return 1;
    if (trace[0] != 123)
        return 2;
    return 0;
}
