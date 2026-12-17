// WG14 N3096 §6.5.2.2p9, §6.5.6. Both recursive calls use the same caller's n.
static unsigned fibonacci(unsigned n) {
    if (n < 2)
        return n;
    return fibonacci(n - 1) + fibonacci(n - 2);
}

int main(void) {
    if (fibonacci(0) != 0 || fibonacci(1) != 1)
        return 1;
    if (fibonacci(2) != 1 || fibonacci(7) != 13)
        return 2;
    if (fibonacci(16) != 987)
        return 3;
    return 0;
}
