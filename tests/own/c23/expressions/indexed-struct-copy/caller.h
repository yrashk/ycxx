// Compare members individually. Padding may change on assignment.
static int matches(const struct Item *p, int n) {
    return p->bytes[0] == n && p->bytes[1] == n + 1 && p->bytes[2] == n + 2 && p->value == -n;
}

int main(void) {
    struct Item a[3] = {{{1, 2, 3}, -1}, {{4, 5, 6}, -4}, {{7, 8, 9}, -7}};
    const struct Item b[2] = {{{10, 11, 12}, -10}, {{253, 254, 255}, -253}};
    if (transfer(a, 1, b, 1) || !matches(a + 1, 253)) return 1;
    if (transfer(a, 1, a, 1) || !matches(a + 1, 253)) return 2;
    if (advance(a, 1, b, 0) != 21 || !matches(a + 1, 10)) return 3;
    if (!matches(a, 1) || !matches(a + 2, 7)) return 4;
    return !matches(b, 10) || !matches(b + 1, 253);
}
