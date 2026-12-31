extern "C" {
#include "api.h"
}

int main() {
    if (compact_size() != sizeof(Compact) || compact_align() != alignof(Compact)) return 1;
    if (large_size() != sizeof(Large) || large_align() != alignof(Large)) return 2;

    // Each object keeps the same active member across all calls.
    Compact code;
    code.code = 47;
    if (read_code(&code) != 47) return 3;
    if (store_code(&code, 127) != 63 || code.code != 63) return 4;
    if (advance_code(&code) != 63 || code.code != 0) return 5;

    Compact delta;
    delta.delta = -123456789;
    if (read_delta(&delta) != -123456789) return 6;

    Large bias;
    bias.bias = -3001;
    if (read_bias(&bias) != -3001) return 7;
    if (adjust_bias(&bias, 31) != -2970 || bias.bias != -2970) return 8;

    Large count;
    count.count = 131071;
    return advance_count(&count) != 0 || count.count != 0;
}
