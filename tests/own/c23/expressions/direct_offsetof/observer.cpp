extern "C" {
#include "api.h"
}

int main() {
    if (sequence_offset() != __builtin_offsetof(Frame, sequence))
        return 1;
    if (flags_offset() != __builtin_offsetof(Packet, flags))
        return 2;
    return ticks_offset() != __builtin_offsetof(Payload, ticks);
}
