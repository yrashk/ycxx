extern "C" {
#include "api.h"
}

int main() {
    const Gauge first = {43};
    Gauge second = {77};
    Reading *slot = &first;
    if (forward(slot) != &first || forward(nullptr) != nullptr)
        return 1;
    publish(&slot, &second);
    if (slot != &second || slot->level != 77 || first.level != 43)
        return 2;
    publish(&slot, nullptr);
    return slot != nullptr;
}
