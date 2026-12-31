extern "C" {
#include "api.h"
}

static int raises;
static int drops;
static int triples;

extern "C" int raise_by_five(int n) {
    ++raises;
    return n + 5;
}

extern "C" int lower_by_nine(int n) {
    ++drops;
    return n - 9;
}

extern "C" int triple(int n) {
    ++triples;
    return 3 * n;
}

int main() {
    if (fixed(triple, 0, 12) != 17) return 1;
    if (fixed(triple, 1, 12) != 36) return 2;
    if (fixed(triple, 2, 12) != 3) return 3;
    if (raises != 1 || drops != 1 || triples != 1) return 4;
    // Add the incremented index to each callback result.
    if (inferred(triple, 0, -7) != -15) return 5;
    if (inferred(triple, 1, -7) != 0) return 6;
    if (inferred(triple, 2, -7) != -18) return 7;
    if (inferred(raise_by_five, 2, -7) != 1) return 8;
    return raises != 3 || drops != 2 || triples != 2;
}
