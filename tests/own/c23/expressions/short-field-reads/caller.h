int main(void) {
    struct Sample a[3] = {{7, 17, 2}, {-3, 29, 65535}, {-32768, 41, 32768}};
    if (difference(a) != -5 || difference(a + 1) != 65538) return 1;
    if (difference(a + 2) != 65536) return 2;
    if (negative(a, 2) != -32768 || negative(a + 1, -1) != 7) return 3;
    if (!high(a, 1) || high(a, 2)) return 4;
    if (!wrapped(a + 1) || wrapped(a + 2)) return 5;
    if (!below(a) || below(a + 1)) return 6;
    return a[0].guard != 17 || a[1].guard != 29 || a[2].guard != 41;
}
