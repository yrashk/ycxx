int main(void) {
    if (publish(observe)) return 1;
    struct Pair pair = {};
    pair.lane[0] = 7;
    pair.lane[1] = -11;
    if (apply(combine, pair, 19) != 40 || pair.lane[0] != 7 || pair.lane[1] != -11) return 2;

    struct Block block = {};
    block.lane[0] = 2;
    block.lane[1] = -3;
    block.lane[2] = 5;
    block.lane[3] = -7;
    block.lane[4] = 11;
    block.lane[5] = -13;
    if (fold(accumulate, block, 1) != 101 || calls != 6) return 3;
    if (step(track, block, 2) || visits != 4) return 4;
    return block.lane[0] != 2 || block.lane[5] != -13;
}
