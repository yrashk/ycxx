// WG14 N3096 6.7.10, 6.5.2.1, 6.5.3.1. Accumulate counts across two batches.
static void tally(const unsigned samples[], int count, unsigned bins[]) {
    for (int i = 0; i < count; ++i)
        ++bins[samples[i]];
}

int main(void) {
    unsigned samples[] = {5, 0, 3, 5, 2, 0, 5, 5, 3};
    unsigned bins[6] = {};
    unsigned expected[] = {2, 0, 1, 2, 0, 4};
    tally(samples, 4, bins);
    if (bins[0] != 1 || bins[3] != 1 || bins[5] != 2)
        return 1;
    tally(samples + 4, 5, bins);
    for (int i = 0; i < 6; ++i)
        if (bins[i] != expected[i])
            return 2;
    return 0;
}
