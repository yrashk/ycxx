#include "slots.h"
#include "variant.h"

static int calls;
extern "C" int alpha(int x) { ++calls; return x + 11; }
extern "C" int bravo(int x) { ++calls; return x + 23; }
extern "C" long wrong(int x) { return x; }

int main() {
    Slots empty{nullptr, bravo};
    Slots occupied{bravo, alpha};
    Slots absent{alpha, nullptr};
    if (install(nullptr) != -1 || install(&empty) != 0 || install(&occupied) != 0) return 1;
    if (empty.first != SELECTED || empty.spare != bravo) return 2;
    if (occupied.first != bravo || occupied.spare != alpha || calls != 0) return 3;
    if (invoke_spare(nullptr, 7) != -2 || invoke_spare(&absent, 7) != -2 || calls != 0) return 4;
    if (invoke_spare(&empty, 7) != 30 || calls != 1) return 5;
    if (invoke_spare(&occupied, 7) != 18 || calls != 2) return 6;
    if (empty.first(7) != (empty.first == alpha ? 18 : 30) || calls != 3) return 7;
    return 0;
}
