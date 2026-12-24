#include "batch.h"

extern "C" {
extern Batch blank;
extern Batch partial;
extern Batch selected;
extern Batch positional;
}

static bool matches(const Batch &batch, int code, unsigned long stamp) {
    if (batch.code != code || batch.stamp != stamp) return false;
    for (int lane : batch.lanes)
        if (lane != 0) return false;
    for (const Node &entry : batch.entries)
        if (entry.next != nullptr || entry.mark != 0U) return false;
    for (int *slot : batch.slots)
        if (slot != nullptr) return false;
    return true;
}

int main() {
    if (!matches(blank, 0, 0)) return 1;
    if (!matches(partial, -7, 0x10000000BUL)) return 2;
    if (!matches(selected, 0, 31UL)) return 3;
    if (!matches(positional, 19, 0x800000001UL)) return 4;
    return 0;
}
