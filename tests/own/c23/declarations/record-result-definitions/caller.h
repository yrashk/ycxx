int main(void) {
    struct Block block = {{2, -3, 5, -7, 11, -13}};
    struct Block out = summary(block, 4);
    int original[] = {2, -3, 5, -7, 11, -13};
    int expected[] = {6, 2, 11, 0, 19, -4};
    for (int i = 0; i < LANES; ++i) {
        if (out.lane[i] != expected[i] || block.lane[i] != original[i]) return 1;
    }

    struct Five five = {{17, -19, 23, -29, 31}};
    struct Five changed = adjust(1, 3, 5, 9, 11, 17, 19, 27, 29, five, 39);
    if (changed.lane[0] != 15 || changed.lane[1] != -23 || changed.lane[2] != 17) return 2;
    if (changed.lane[3] != -37 || changed.lane[4] != 21) return 3;
    if (five.lane[0] != 17 || five.lane[1] != -19 || five.lane[2] != 23) return 4;
    if (five.lane[3] != -29 || five.lane[4] != 31) return 5;

    struct Four four = {{-41, 43, -47, 53}};
    struct Four copy = snapshot(four);
    for (int i = 0; i < 4; ++i)
        if (copy.lane[i] != four.lane[i]) return 6;

    struct Triple three = {{7, -11, 13}};
    struct Triple moved = shift(-8, three, 31);
    if (moved.lane[0] != -1 || moved.lane[1] != -11 || moved.lane[2] != 44) return 7;
    if (three.lane[0] != 7 || three.lane[2] != 13) return 8;

    struct Pair pair = {{-6, 3}};
    struct Pair result = update(pair, 2);
    if (result.lane[0] != -4 || result.lane[1] != 6) return 9;
    if (pair.lane[0] != -6 || pair.lane[1] != 3) return 10;

    struct Single one = {{-37}};
    struct Single opposite = negate(one);
    if (opposite.lane[0] != 37 || one.lane[0] != -37) return 11;

    struct Event event = {59, -17};
    struct Event next = advance(event);
    if (next.time != 42 || next.change != -17) return 12;
    return event.time != 59 || event.change != -17;
}
