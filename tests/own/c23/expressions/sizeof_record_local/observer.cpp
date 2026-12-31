extern "C" {
#include "api.h"
}

static int calls;
static unsigned long sizes[3];

extern "C" void observe(unsigned long bytes) {
    if (calls < 3) sizes[calls] = bytes;
    ++calls;
}

int main() {
    if (packet_size() != sizeof(Packet)) return 1;
    if (label_size() != sizeof(Label)) return 2;
    measure();
    if (calls != 3 || sizes[0] != sizeof(Packet)) return 3;
    return sizes[1] != sizeof(Label) || sizes[2] != sizeof(Packet);
}
