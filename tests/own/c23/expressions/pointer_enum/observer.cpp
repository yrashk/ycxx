extern "C" {
#include "api.h"
}

int main() {
    unsigned char small[7] = {};
    unsigned char large[13] = {};
    if (pick(6, small, large) != small || pick(7, small, large) != small) return 1;
    if (pick(8, small, large) != large) return 2;
    if (custom(6, 4, small, large) != large) return 3;
    if (custom(8, 9, small, large) != small) return 4;
    return empty() != nullptr;
}
