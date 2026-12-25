// [dcl.link]. Both C relays pass the original address and signed argument to this observer.
extern "C" {
#include "formals.h"
}

struct Pending { int value; };
static int called;
extern "C" int record_callback(int input) {
    ++called;
    return input;
}

static Packet absent{31, nullptr, 42};
static Packet present{51, record_callback, 62};
static Pending pending{73};

extern "C" int observe_snapshot(const Snapshot *packet, int code) {
    if (packet == &absent && code == 4 && !packet->callback) return code;
    if (packet == &present && code == -7 && packet->callback == record_callback) return code + 15;
    return 0;
}

extern "C" int observe_pending(int code, Ticket *packet) {
    if (packet == &pending && code == -21) return packet->value;
    if (packet == nullptr && code == 17) return code;
    return 0;
}

int main() {
    if (relay_snapshot(&absent, 4) != 4 || relay_snapshot(&present, -7) != 8) return 1;
    if (relay_pending(-21, &pending) != 73 || relay_pending(17, nullptr) != 17) return 2;
    if (present.marker != 51 || absent.seal != 42) return 3;
    return called != 0;
}
