// N3096 6.5.13-15 and 6.7.10. A zero divisor only occurs in skipped operands.
static int check(int divisor, int expected) {
    int data[] = {divisor ? 12 / divisor : -1,
                  divisor && 12 / divisor, !divisor || 12 / divisor};
    if (data[0] != expected) return 1;
    if (data[1] != (expected > 0)) return 2;
    return data[2] != (expected != 0);
}

int main(void) {
    if (check(0, -1)) return 1;
    if (check(3, 4)) return 2;
    return check(20, 0);
}
