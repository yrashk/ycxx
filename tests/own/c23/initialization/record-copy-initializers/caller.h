static int matches(const struct Row *p, int n, int key) {
    return p->code[0] == n && p->code[1] == n + 1 && p->code[2] == n + 2 && p->key == key;
}

int main(void) {
    struct Row a[4] = {{{1, 2, 3}, 7}, {{4, 5, 6}, 13}, {{7, 8, 9}, -17}, {{10, 11, 12}, 23}};
    if (snapshot(a, a, 0) != 1) return 1;
    if (!matches(a, 1, -41) || !matches(a + 1, 1, 7)) return 2;
    shift(a, 4);
    if (!matches(a, 1, 7) || !matches(a + 1, 7, -17)) return 3;
    if (!matches(a + 2, 10, 23) || !matches(a + 3, 10, 23)) return 4;
    if (snapshot(a, a, 2) != 3) return 5;
    return !matches(a, 10, -41) || !matches(a + 1, 10, 23) || !matches(a + 2, 10, 23);
}
