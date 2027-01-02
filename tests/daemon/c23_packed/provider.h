// A prefix mismatch returns 128 plus the first failing position.
// Otherwise each trailing mismatch sets one bit in argument order.
int after8(int p1, int p2, int p3, int p4, int p5, int p6, int p7, int p8,
           struct First first, int between, struct Last last, int end) {
    if (p1 != 101) return 129;
    if (p2 != -102) return 130;
    if (p3 != 103) return 131;
    if (p4 != -104) return 132;
    if (p5 != 105) return 133;
    if (p6 != -106) return 134;
    if (p7 != 107) return 135;
    if (p8 != -108) return 136;
    int mask = 0;
    if (first.a[0] != -313) mask = mask + 1;
    if (between != 317) mask = mask + 2;
    if (last.a[0] != -331) mask = mask + 4;
    if (last.a[1] != 337) mask = mask + 8;
    if (last.a[2] != -347) mask = mask + 16;
    if (end != 349) mask = mask + 32;
    return mask;
}

int after9(int p1, int p2, int p3, int p4, int p5, int p6, int p7, int p8, int p9,
           struct First first, int between, struct Last last, int end) {
    if (p1 != 121) return 129;
    if (p2 != -122) return 130;
    if (p3 != 123) return 131;
    if (p4 != -124) return 132;
    if (p5 != 125) return 133;
    if (p6 != -126) return 134;
    if (p7 != 127) return 135;
    if (p8 != -128) return 136;
    if (p9 != 129) return 137;
    int mask = 0;
    if (first.a[0] != -333) mask = mask + 1;
    if (between != 339) mask = mask + 2;
    if (last.a[0] != -351) mask = mask + 4;
    if (last.a[1] != 357) mask = mask + 8;
    if (last.a[2] != -367) mask = mask + 16;
    if (end != 369) mask = mask + 32;
    return mask;
}
