int main(void) {
    struct Pair small = {};
    small.lane[0] = -3;
    small.lane[1] = 7;
    struct Block large = {};
    large.lane[0] = 11;
    large.lane[1] = -13;
    large.lane[2] = 17;
    large.lane[3] = -19;
    large.lane[4] = 23;
    large.lane[5] = -29;
    if (relay(&small, small, 31, &large, large, -37)) return 1;
    if (small.lane[0] != -3 || small.lane[1] != 7) return 2;
    if (large.lane[0] != 11 || large.lane[1] != -13 || large.lane[2] != 17) return 3;
    if (large.lane[3] != -19 || large.lane[4] != 23 || large.lane[5] != -29) return 4;

    struct Single one = {};
    struct Triple three = {};
    one.lane[0] = -41;
    three.lane[0] = -47;
    three.lane[1] = 53;
    three.lane[2] = -59;
    return check_stack(1, 2, 3, 4, 5, 6, 7, 8, 9, one, 43, three, 61);
}

// Eight integers exhaust the general argument registers on all three targets.
int verify(int a, int b, int c, int d, int e, int f, int g, int h,
           struct Pair small, int bias, struct Block large, int tail) {
    if (a != 1 || b != 2 || c != 3 || d != 4) return 1;
    if (e != 5 || f != 6 || g != 7 || h != 8) return 2;
    if (small.lane[0] != -3 || small.lane[1] != 38 || bias != 31) return 3;
    if (large.lane[0] != 11 || large.lane[1] != -13 || large.lane[2] != 17) return 4;
    if (large.lane[3] != -19 || large.lane[4] != 23 || large.lane[5] != -66) return 5;
    small.lane[0] = tail;
    large.lane[0] = bias;
    return small.lane[0] != -37 || large.lane[0] != 31;
}
