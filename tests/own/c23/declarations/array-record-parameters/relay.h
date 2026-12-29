int relay(struct Pair *source, struct Pair small, int bias, struct Block *origin,
          struct Block large, int tail) {
    if (source == &small || origin == &large) return 1;
    small.lane[1] = small.lane[1] + bias;
    large.lane[5] = large.lane[5] + tail;
    if (verify(1, 2, 3, 4, 5, 6, 7, 8, small, bias, large, tail)) return 2;
    return small.lane[0] != -3 || large.lane[0] != 11;
}
