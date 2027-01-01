// Exit codes follow the argument order, counting each array element separately.
// The eight-int case starts at 1 and the nine-int case starts at 21.
int after8(int p1, int p2, int p3, int p4, int p5, int p6, int p7, int p8,
           struct First first, int between, struct Last last, int end) {
    if (p1 != 101) return 1;
    if (p2 != -102) return 2;
    if (p3 != 103) return 3;
    if (p4 != -104) return 4;
    if (p5 != 105) return 5;
    if (p6 != -106) return 6;
    if (p7 != 107) return 7;
    if (p8 != -108) return 8;
    if (first.a[0] != -313) return 9;
    if (between != 317) return 10;
    if (last.a[0] != -331) return 11;
    if (last.a[1] != 337) return 12;
    if (last.a[2] != -347) return 13;
    if (end != 349) return 14;
    return 0;
}

int after9(int p1, int p2, int p3, int p4, int p5, int p6, int p7, int p8, int p9,
           struct First first, int between, struct Last last, int end) {
    if (p1 != 121) return 21;
    if (p2 != -122) return 22;
    if (p3 != 123) return 23;
    if (p4 != -124) return 24;
    if (p5 != 125) return 25;
    if (p6 != -126) return 26;
    if (p7 != 127) return 27;
    if (p8 != -128) return 28;
    if (p9 != 129) return 29;
    if (first.a[0] != -333) return 30;
    if (between != 339) return 31;
    if (last.a[0] != -351) return 32;
    if (last.a[1] != 357) return 33;
    if (last.a[2] != -367) return 34;
    if (end != 369) return 35;
    return 0;
}
