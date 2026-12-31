// N3096 6.2.4, 6.3.1.3, 6.6 and 6.7.10. The unnamed field takes no initializer.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

struct Stamp ordered = {75, 1800, 455, -41};
struct Stamp revised = {.kind = 31, .zone = 219, .kind = 2, -501};
struct Stamp blank = {};

int expose_stamps(void) {
    static struct Stamp rows[4] = {
        {27, -711, 195, 53},
        {.zone = 255, .serial = -29, .delta = -1, 17},
        {.kind = 6, .delta = -837, .delta = 324}
    };
    return inspect_stamps(rows);
}
