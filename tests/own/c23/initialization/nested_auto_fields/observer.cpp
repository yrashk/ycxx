extern "C" {
#include "api.h"
}

static int calls;

extern "C" int inspect(Packet *packet) {
    ++calls;
    if (calls == 1) {
        if (packet->prefix != 0 || packet->suffix != 23)
            return 1;
        return packet->part.base != 11 || packet->part.flags != static_cast<unsigned char>(-3) ||
               packet->part.count != 17;
    }
    if (calls == 2) {
        if (packet->prefix != 29 || packet->suffix != 41)
            return 2;
        return packet->part.base != 31 || packet->part.flags != 67 || packet->part.count != 37;
    }
    if (packet->prefix != 43 || packet->suffix != 61)
        return 3;
    return packet->part.base != -71 || packet->part.flags || packet->part.count;
}

int main() {
    if (cross(-3) || calls != 1)
        return 1;
    if (patch(67) || calls != 2)
        return 2;
    return replace(-71) || calls != 3;
}
