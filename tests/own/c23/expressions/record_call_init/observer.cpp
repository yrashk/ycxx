extern "C" {
#include "api.h"
}

static int pair_calls;
static int block_calls;

extern "C" Pair make_pair(int n) {
    ++pair_calls;
    return Pair{n + 13, n - 23};
}

extern "C" Block make_block(int n) {
    ++block_calls;
    return Block{{n, -7, n + 3, 11, -13, n - 17}};
}

static int wide_calls;
static int prior;
static int stride;

extern "C" Block wide(int n, int delta) {
    ++wide_calls;
    prior = n;
    stride = delta;
    return Block{{n, delta, n + delta, n - delta, n * delta, delta - n}};
}

int main() {
    if (read_pair(9) != 80 || pair_calls != 1 || block_calls != 0) return 1;
    if (read_block(21) != 6 || block_calls != 1 || pair_calls != 1) return 2;
    if (read_pair(-37) != -12 || pair_calls != 2 || block_calls != 1) return 3;
    if (read_block(-5) != -254 || block_calls != 2 || pair_calls != 2) return 4;
    if (read_wide(12) != 122 || wide_calls != 1 || prior != 12 || stride != 7) return 5;
    if (read_wide(-4) != -22 || wide_calls != 2 || prior != -4 || stride != 7) return 6;
    return 0;
}
