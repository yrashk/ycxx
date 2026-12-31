extern "C" {
#include "api.h"
}

static Sender sender{17, 0};
static const int input = 29;
static int calls;
static bool failed;

extern "C" Receipt submit(Sender *owner, const void *data, unsigned long *size,
                          void *out, unsigned long *written, Action action) {
    ++calls;
    if (owner != &sender || data != &input || !size || out || written ||
        *size != (calls == 1 ? 0x100000013UL : 41UL) ||
        action != (calls == 1 ? Queue : Flush)) {
        failed = true;
        return Blocked;
    }
    ++owner->count;
    *size = 0;
    return action == Queue ? Blocked : Delivered;
}

int main() {
    unsigned long length = 0x100000013UL;
    if (relay(&sender, &input, length, Queue) != Blocked || failed || calls != 1) return 1;
    if (length != 0x100000013UL || sender.count != 1) return 2;
    if (relay(&sender, &input, 41UL, Flush) != Delivered || failed || calls != 2) return 3;
    return sender.serial != 17 || sender.count != 2;
}
