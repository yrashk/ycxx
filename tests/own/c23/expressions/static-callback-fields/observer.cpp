extern "C" {
#include "api.h"

int advance(int n) { return 3 * n + 1; }

extern Handler direct;
extern Handler omitted;
extern Handler empty;
extern Handler cleared;
extern Handler replaced;
}

int main()
{
    if (direct.step != advance || direct.tag != 23 || direct.bias != 11) return 1;
    if (omitted.step || omitted.tag || omitted.bias != 31) return 2;
    if (empty.step || empty.tag != 7 || empty.bias) return 3;
    if (cleared.step || cleared.tag || cleared.bias != 19) return 4;
    if (!replaced.step || replaced.step == advance || replaced.tag != -3 || replaced.bias != 29) return 5;
    if (direct.step(direct.tag) != 70 || replaced.step(replaced.bias) != 12) return 6;
    omitted.step = replaced.step;
    replaced.step = nullptr;
    return omitted.step(5) != -12 || direct.step(-2) != -5;
}
