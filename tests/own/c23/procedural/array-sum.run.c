// WG14 N3096 6.5.6, 6.5.2.4, 6.5.16.2. Walk a half-open range of pointers.
static long sum(const int *first, const int *last) {
    long total = 0;
    while (first != last)
        total += *first++;
    return total;
}

int main(void) {
    int values[] = {-12, 30000, 30000, -5, 9, -30};
    if (sum(values + 6, values + 6) != 0)
        return 1;
    if (sum(values, values + 1) != -12)
        return 2;
    if (sum(values + 1, values + 4) != 59995L)
        return 3;
    if (sum(values, values + 6) != 59962L)
        return 4;
    return 0;
}
