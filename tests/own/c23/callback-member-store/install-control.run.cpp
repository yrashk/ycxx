// [dcl.fct], [conv.func] and [expr.assign]. The array parameter adjusts to a pointer.
#include "records.h"

int default_alloc(const unsigned char *bytes, int count, int scale) {
    return bytes[0] + count * scale;
}

int install_callback(SlotRef slot) {
    if (!slot->alloc)
        slot->alloc = default_alloc;
    return 11;
}

int main() {
    CallbackSlot slot{17, nullptr, nullptr};
    if (install_callback(&slot) != 11 || slot.alloc != default_alloc) return 1;
    const unsigned char bytes[] = {29};
    return slot.alloc(bytes, -2, 3) != 23;
}
