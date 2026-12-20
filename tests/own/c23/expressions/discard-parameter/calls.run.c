// N3096 6.5.4 and 6.8.3. The integer return values are unused.
static int append(int *p, int digit) {
    *p = *p * 10 + digit;
    return -1;
}

int main(void) {
    int n = 0;
    (void)append(&n, 1);
    if (n != 1) return 1;
    (void)append(&n, 2), (void)append(&n, 3);
    if (n != 123) return 2;
    return (void)append(&n, 4), n != 1234;
}
