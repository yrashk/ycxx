// N3220 6.7.11p23, 6.5.7p9, 6.5.10, 6.5.3.5p2 and 6.5.17.3.
static int sum(const int *p, const int *end) {
    int total = 0;
    while (p != end)
        total += *p++;
    return total;
}

int main(void) {
    int values[] = {17, 4, 8, 2};
    if (sum(1 + values, 4 + values) != 14)
        return 1;
    if (sum(values, values) != 0)
        return 2;
    return 0;
}
