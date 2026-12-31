extern "C" {
#include "api.h"
}

int main() {
    Slots slots{13, nullptr, nullptr};
    unsigned char byte = 17;
    const unsigned char code = 23;
    assign_slots(&slots, &byte, &code);
    if (slots.target != &byte || slots.source != &code) return 1;
    share(&slots, &byte);
    if (slots.target != &byte || slots.source != &byte) return 2;

    int dest = 31;
    const int src = -37;
    bind_ints(&slots, &dest, &src);
    if (slots.target != &dest || slots.source != &src) return 3;
    *static_cast<int *>(slots.target) = *static_cast<const int *>(slots.source);
    reset_slots(&slots);
    if (slots.target || slots.source || slots.guard != 13) return 4;
    return dest != -37 || byte != 17;
}
