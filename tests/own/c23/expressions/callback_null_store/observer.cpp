extern "C" {
#include "api.h"
}

static int calls;

extern "C" int original(int n) {
    return n - 5;
}

extern "C" int replacement(int n) {
    ++calls;
    return n + 17;
}

int main() {
    Slot slot{73, original, original};
    if (clear_zero(&slot) != 1 || slot.action != nullptr || calls) return 1;
    if (reinstall(&slot, 6) != 23 || slot.action != replacement || calls != 1) return 2;
    if (clear_nullptr(&slot) != 1 || slot.action != nullptr || calls != 1) return 3;
    if (reinstall(&slot, -9) != 8 || slot.action != replacement || calls != 2) return 4;
    return slot.marker != 73 || slot.spare != original;
}
