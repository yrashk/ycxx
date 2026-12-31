extern "C" {
#include "api.h"
}

struct Hidden { int unused; };
static_assert(alignof(Hidden) == alignof(Control));
static int calls;
static int last;

extern "C" void notify(int code) {
    ++calls;
    last = code;
}

int main() {
    Control first{13, 0};
    Control second{0, 19};
    Device device{23, reinterpret_cast<Hidden *>(&first)};
    if (poll_device(&device) != 47 || calls != 0) return 1;
    first.enabled = -7;
    if (poll_device(&device) != 47 || calls != 1 || last != 31) return 2;
    first.enabled = 0;
    device.state = reinterpret_cast<Hidden *>(&second);
    if (poll_device(&device) != 47 || calls != 2) return 3;
    second.enabled = 0;
    if (poll_device(&device) != 47 || calls != 2) return 4;
    return device.id != 23 || first.guard != 13 || second.guard != 0;
}
