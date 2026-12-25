// N3220 6.5.18p2, 6.8.6.4 and 6.8.7.3. Continue runs all three step operands.
static int tally(int n) {
    int i = 0;
    int next = 0;
    int total = 0;
    for (i = 1, next = i + 2, total += next; i <= n; ++i, next = i + 2, total += next) {
        if (i == 2)
            continue;
        total += i, ++total;
    }
    return total;
}

int main(void) {
    if (tally(0) != 3)
        return 1;
    // Initial 3, step contributions 4 + 5 + 6 and body contributions 2 + 4.
    if (tally(3) != 24)
        return 2;
    return 0;
}
