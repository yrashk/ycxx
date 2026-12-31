extern "C" {
#include "api.h"
}

int main() {
    if (round_trip(-9) != -9 || round_trip(11) != 11) return 1;
    if (route(0) != Dropped || route(1) != Sent) return 2;
    if (nested(0) != -17 || nested(1) != -17) return 3;
    return round_trip(0) != 0;
}
