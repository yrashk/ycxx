// N3220 6.5.3.2p1-2 and 6.8.6.2.
static int weighted(const int *p, int n) {
    int i = 0;
    int total = 0;
    while (i < n) {
        total = total + p[i] * 2 + (n - i - 1)[p] * i;
        i = i + 1;
    }
    return total;
}

int main(void) {
    int a[] = {3, 7, 2};
    // Twice the sum plus 0 * 2 + 1 * 7 + 2 * 3.
    if (weighted(a, 3) != 37)
        return 1;
    return 0;
}
