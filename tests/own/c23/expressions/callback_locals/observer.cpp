extern "C" {
#include "api.h"
}

static int adjustments;
static int doubles;

extern "C" int adjust(int n) {
    ++adjustments;
    return n - 7;
}

extern "C" int twice(int n) {
    ++doubles;
    return n * 2;
}

int main() {
    if (from_function(23) != 16 || adjustments != 1 || doubles) return 1;
    if (from_copy(twice, -5) != -10 || adjustments != 1 || doubles != 1) return 2;
    if (shadow(twice, 12) != 34 || adjustments != 2 || doubles != 3) return 3;
    if (from_copy(adjust, 10) != 3 || adjustments != 3 || doubles != 3) return 4;
    return 0;
}
