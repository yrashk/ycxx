// N3096 6.2.4 and 6.7.10. Reentering the block preserves the updated value.
static int advance(void) {
    static int total = {3 * 4,};
    static const int step = {5};
    total += step;
    return total;
}

int main(void) {
    if (advance() != 17) return 1;
    return advance() != 22;
}
