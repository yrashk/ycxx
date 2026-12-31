extern "C" {
#include "api.h"
}

int main() {
    if (combine(19) != 24 || combine(-23) != -18)
        return 1;
    if (separate(43) != 52 || separate(-17) != -8)
        return 2;
    if (fixed(67) != 67 || fixed(-37) != -37)
        return 3;
    return 0;
}
