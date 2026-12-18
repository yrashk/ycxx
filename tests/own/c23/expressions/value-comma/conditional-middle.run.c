// N3220 6.5.16 and 6.5.18p3. The middle expression includes both calls.
static int append(int *p, int digit) {
    p[0] = p[0] * 10 + digit;
    return digit;
}

static int choose(int *p, int flag) {
    return flag ? append(p, 2), append(p, 7) : append(p, 4);
}

int main(void) {
    int trace[] = {0};
    if (choose(trace, 0) != 4)
        return 1;
    if (choose(trace, 1) != 7)
        return 2;
    if (trace[0] != 427)
        return 3;
    return 0;
}
