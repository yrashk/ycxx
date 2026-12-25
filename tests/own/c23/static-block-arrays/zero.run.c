// N3096 6.2.4 and 6.7.10. The two zero-initialized arrays retain later writes.
static int check(int later) {
    static int counts[2];
    static short offsets[3] = {};
    static const unsigned char padding[2];
    if (padding[0] || padding[1]) return 1;
    if (counts[1] || offsets[0] || offsets[2]) return 2;
    if (later) return counts[0] != 14 || offsets[1] != -7;
    if (counts[0] || offsets[1]) return 3;
    counts[0] = 14;
    offsets[1] = -7;
    return 0;
}

int main(void) {
    if (check(0)) return 1;
    return check(1);
}
