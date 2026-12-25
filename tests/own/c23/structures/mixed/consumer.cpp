// [dcl.link], [expr.call]. WG14 N3096 6.5.2.2 on the provider side.
#include "library.h"

extern "C" Score accumulate(Block block, int index, Score total) {
    int value = block.lane[index];
    block.lane[LANES - 1] = 0;
    return total + value * (index + 1);
}

int main() {
    Block input{};
    input.lane[0] = -6;
    input.lane[LANES - 1] = 3;
    Block out = summary(input, 2);
    if (input.lane[0] != -6 || input.lane[LANES - 1] != 3)
        return 101;
    if (out.lane[0] != -4 || out.lane[LANES - 1] != LANES + 4)
        return 102;
    Score seed = sizeof(Score) == 8 ? 4294967299LL : -17;
    if (fold(out, 0, seed, nullptr) != seed)
        return 103;
    // {-4,6} or {-4,3,4,5,6,10}, weighted by one-based position.
    Score expected = seed + (LANES == 2 ? 8 : 124);
    if (fold(out, LANES, seed, accumulate) != expected)
        return 104;
    return BONUS;
}
