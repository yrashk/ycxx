extern "C" {
#include "api.h"
}

static Ticket *active;
static int calls;
static int original;

extern "C" void stamp(void *address) {
    ++calls;
    active = static_cast<Ticket *>(address);
    original = active->code;
    active->code += 7;
}

extern "C" int inspect(const void *address, int code, int guard) {
    ++calls;
    const Ticket *item = static_cast<const Ticket *>(address);
    bool failed = item != active || code != original || item->code != code + 7 ||
                  guard != 43 || item->guard != guard;
    active = nullptr;
    return failed;
}

int main() {
    if (submit(-29) != -22 || calls != 2) return 1;
    return submit(31) != 38 || calls != 4;
}
