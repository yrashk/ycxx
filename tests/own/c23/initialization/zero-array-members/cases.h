#include "packet.h"

int exercise(void) {
    for (int i = 0; i < 3; ++i) {
        struct Packet empty = {};
        struct Packet explicit_fields = {17, {{}, -23}, {}, 41};
        struct Packet omitted = {53};
        if (inspect(&empty, 0)) return 1;
        if (inspect(&explicit_fields, 1)) return 2;
        if (inspect(&omitted, 2)) return 3;
    }
    return 0;
}
