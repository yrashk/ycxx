extern "C" {
#include "api.h"
}

int main() {
    if (initialized(0) != -13 || initialized(1) != 23) return 1;
    if (assigned(0) != 0 || assigned(-7) != 23) return 2;
    return preserved() != -13;
}
