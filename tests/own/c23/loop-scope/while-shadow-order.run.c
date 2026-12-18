// N3220 6.2.1p4,7, 6.2.4p6 and 6.8.1p3.
int main(void) {
    int value = 7, step = 0, sum = 0;
    while (step < 3) {
        // The first initializer sees the outer value, the last sees the inner one.
        int base = value + step, value = base * 2, copy = value + 1;
        value = value + 3;
        sum = sum + value + copy;
        step = step + 1;
    }
    if (value != 7)
        return 1;
    // The three iterations contribute 32, 36 and 40.
    if (sum != 108)
        return 2;
    return 0;
}
