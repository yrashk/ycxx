// N3096 §§6.2.4p3, 6.7.10p11. Each declaration owns one object for all calls.
int *first(void) {
    static int count;
    return &count;
}

int *second(void) {
    static int count = 6 * 7;
    return &count;
}

int main(void) {
    int *a = first();
    int *b = second();
    if (a == b || *a != 0 || *b != 42) return 1;
    *a = 11;
    *b = 17;
    if (first() != a || second() != b) return 2;
    if (*first() != 11 || *second() != 17) return 3;
    return 0;
}
