extern "C" {
#include "api.h"
}

int main() {
    Gauge g{5, 1023, -113, 45};
    if (pre_inc(&g) != 0 || g.count != 0) return 1;
    if (pre_dec(&g) != 1023 || g.count != 1023) return 2;
    if (post_inc(&g) != 1023 || g.count != 0) return 3;
    if (post_dec(&g) != 0 || g.count != 1023) return 4;
    if (g.lead != 5 || g.bias != -113 || g.tail != 45) return 5;

    if (add_count(&g, 3) != 2 || g.count != 2) return 6;
    // 2 - 5 wraps to 1021, then 3063 wraps to 1015 and 1015 % 17 is 12.
    // The shifts leave 4. The three bitwise operations yield 81, 83 and 3.
    mix_count(&g);
    if (g.count != 3 || g.bias != -113 || g.lead != 5) return 7;
    // The division uses signed int, then -1 converts to the ten-bit range.
    if (divide_count(&g, -2) != 1023 || g.count != 1023) return 8;
    if (adjust_bias(&g, 113) != -226 || g.bias != -226) return 9;
    if (old_bias(&g) != -226 || g.bias != -227) return 10;
    if (new_bias(&g) != -226 || g.bias != -226) return 11;
    if (g.count != 1023 || g.tail != 45) return 12;

    if (compare_add(&g) || g.count != 0) return 13;
    if (compare_pre(&g) || g.count != 1) return 14;
    return g.lead != 5 || g.bias != -226 || g.tail != 45;
}
