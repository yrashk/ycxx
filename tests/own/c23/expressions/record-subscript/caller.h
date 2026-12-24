int main() {
    Entry a[4] = {{{1}, 11, 2}, {{3}, -3, 4}, {{5}, 33, 6}, {{7}, 44, 8}};
    Symbol b[3] = {{1, 17}, {2, 0xf1234567U}, {3, 29}};
    if (read_key(a, 2) != 33 || read_key(a + 2, -1) != -3) return 1;
    if (!converted(a, 1) || converted(a, 0)) return 2;
    if (!high(b, 1) || high(b, 2)) return 3;
    if (!position(a, 2, a + 2) || position(a, 2, a + 1)) return 4;
    if (!view(a + 2, -1, a + 1) || !view(a, 4, a + 4)) return 5;
    return a[1].suffix != 4 || a[2].prefix[0] != 5 || b[1].prefix != 2;
}
