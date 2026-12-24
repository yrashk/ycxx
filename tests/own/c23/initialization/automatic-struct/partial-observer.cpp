extern "C" {
#include "partial.h"
int inspect_pair(struct Pair *pair) {
    return pair->first == 41 && pair->second == 0xf1234567U;
}
int verify(struct Slot *slot) {
    if (slot->code != 0 || slot->count != 0U || slot->action != nullptr) return 1;
    return 27;
}
}

int main() {
    return reset() != 27 || pair_case() != 1;
}
