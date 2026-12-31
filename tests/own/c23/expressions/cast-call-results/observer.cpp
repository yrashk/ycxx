extern "C" {
#include "api.h"
}

struct Opaque { int unused; };
static_assert(alignof(Opaque) == alignof(Packet));
static Packet input{13};
static int output = 29;
static int calls;

extern "C" void touch(Packet *p) {
    ++calls;
    if (p == &input) p->serial = 41;
}

extern "C" unsigned int code(Packet *p) {
    ++calls;
    return p == &input ? 0xf1234567U : 0;
}

extern "C" unsigned long extent(const Packet *p) {
    ++calls;
    return p == &input ? 0x100000025UL : 0;
}

extern "C" int *successor(Packet *p) {
    ++calls;
    return p == &input ? &output : nullptr;
}

int main() {
    Envelope envelope{53, reinterpret_cast<Opaque *>(&input)};
    update(&envelope);
    if (calls != 1 || input.serial != 41) return 1;
    if (widen(&envelope) != 0xf1234567UL || calls != 2) return 2;
    if (measure(&envelope) != 0x100000025UL || calls != 3) return 3;
    if (next_packet(&envelope) != &output || calls != 4) return 4;
    return envelope.tag != 53 || envelope.context != reinterpret_cast<Opaque *>(&input);
}
