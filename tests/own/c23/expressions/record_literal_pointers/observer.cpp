extern "C" {
#include "api.h"
}

int main() {
    if (initial(43) != 43 || initial(-29) != -29)
        return 1;
    if (advance(-17) != -16 || advance(5) != 6)
        return 2;
    if (preserve(11) != 49 || preserve(-41) != -3)
        return 3;
    return 0;
}
