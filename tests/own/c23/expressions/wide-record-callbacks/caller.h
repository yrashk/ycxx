int main(void) {
    struct Pair pair = {{-7, 11}};
    if (relay(pair, 0, -0x1234567800000003LL, inspect) != -0x56789abc00000007LL) return 1;
    if (reads != 2 || pair.lane[0] != -7) return 2;

    struct Block block = {{2, -3, 5, -7, 11, -13}};
    if (fold(block, 0, -0x7000000000000001LL, accumulate) != -0x7000000000000001LL) return 3;
    if (fold(block, 6, 0x6000000000000002LL, accumulate) != 0x5ffffffffffffffdLL) return 4;
    return visits != 6 || block.lane[0] != 2;
}
