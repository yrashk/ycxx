// N3096 6.5.1.1p3. Only the selected call may change the counters.
static int mark(int *counts, int index) {
    counts[index] += 1;
    return index + 11;
}

int main(void) {
    int counts[] = {0, 0, 0};
    int result = _Generic(mark(counts, 0), unsigned int: mark(counts, 1),
                          int: mark(counts, 2), default: mark(counts, 1));
    if (result != 13)
        return 1;
    if (counts[0] != 0)
        return 2;
    if (counts[1] != 0)
        return 3;
    if (counts[2] != 1)
        return 4;
    return 0;
}
