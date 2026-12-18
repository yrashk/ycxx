// N3220 6.7.11p22, 6.5.7p9, 6.5.10, 6.5.3.5p2 and 6.5.17.3.
static int sum(int *p, int *end) {
    int total = 0;
    while (p != end)
        total += *p++;
    return total;
}

int main(void) {
    int values[5] = {9, 3, 7};
    if (sum(values, values + 5) != 19)
        return 1;
    if (sum(values + 3, values + 5) != 0)
        return 2;
    return 0;
}
