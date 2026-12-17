// WG14 N3096 §6.5.5, §6.8.5.1. Test the divisor before taking the remainder.
static unsigned gcd(unsigned a, unsigned b) {
    while (b != 0) {
        unsigned remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}

int main(void) {
    if (gcd(0, 27) != 27 || gcd(27, 0) != 27)
        return 1;
    if (gcd(42, 42) != 42)
        return 2;
    if (gcd(1071, 462) != 21 || gcd(462, 1071) != 21)
        return 3;
    if (gcd(46368, 28657) != 1)
        return 4;
    return 0;
}
