// N3096 6.5.2.1p2 and 6.5.3.2p3. Form the one-past address without loading an element.
static int distance(const int *base, const int *end) {
    return (int)(end - base);
}

int main(void) {
    int values[] = {5, 8, 13};
    int n = 3;
    if (distance(values, &values[n]) != 3)
        return 1;
    if (distance(values, &n[values]) != 3)
        return 2;
    return 0;
}
