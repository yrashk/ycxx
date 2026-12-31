extern "C" {
#include "api.h"
}

static int splits;
static int made;
static int reversed;
static int seed;
static int errors;

extern "C" Pair split(int n) {
    ++splits;
    return Pair{n + 7, 2 * n - 3};
}

extern "C" Block make_block(int n) {
    ++made;
    seed = n;
    return Block{{n, 17, -9, n + 2, 37, -61}};
}

extern "C" Block reverse_block(Block prior) {
    ++reversed;
    if (made != reversed || prior.lane[0] != seed || prior.lane[1] != 17 ||
        prior.lane[2] != -9 || prior.lane[3] != seed + 2 ||
        prior.lane[4] != 37 || prior.lane[5] != -61) ++errors;
    return Block{{prior.lane[5], prior.lane[4], prior.lane[3],
                  prior.lane[2], prior.lane[1], prior.lane[0]}};
}

int main() {
    if (replace_pair(11) != -39 || splits != 1) return 1;
    if (replace_block(29) != 22 || errors || made != 1 || reversed != 1) return 2;
    if (replace_pair(-4) != 36 || splits != 2) return 3;
    if (replace_block(-13) != -62 || errors || made != 2 || reversed != 2) return 4;
    return 0;
}
