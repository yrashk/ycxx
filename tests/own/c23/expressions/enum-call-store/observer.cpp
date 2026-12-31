extern "C" {
#include "api.h"
}

static int calls;
static int seen[5];

extern "C" Phase sample_phase(int code) {
    if (calls < 5) seen[calls] = code;
    ++calls;
    if (code < 0) return Frozen;
    if (code == 0) return Idle;
    return Running;
}

int main() {
    if (capture(-31) != -23 || calls != 1 || seen[0] != -31) return 1;
    if (capture(0) != 0 || calls != 2 || seen[1] != 0) return 2;
    if (capture(47) != 17 || calls != 3 || seen[2] != 47) return 3;
    if (compare_samples(53, -61) != 40 || calls != 5) return 4;
    return seen[3] != 53 || seen[4] != -61;
}
