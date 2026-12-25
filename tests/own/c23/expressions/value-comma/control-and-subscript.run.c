// N3220 6.5.3.2, 6.5.18 and 6.8.6.2. Retest the entire condition on every trip.
static int advance(int *p) {
    p[0] += 1;
    return p[0];
}

int main(void) {
    int count[] = {0};
    int values[] = {2, 5, 9};
    int total = 0;
    while (advance(count), count[0] < 3)
        total += count[0];
    if (total != 3)
        return 1;
    if (values[advance(count), 1] != 5)
        return 2;
    if (advance(count), count[0] != 5)
        return 3;
    return 0;
}
