extern "C" {
#include "invoke.h"
}

static int calls;
extern "C" int first(int x, int y) {
    ++calls;
    return 10 * x + y;
}
extern "C" int second(int x, int y) {
    ++calls;
    return x - y;
}

int main() {
    Dispatch primary{11, first, second};
    Dispatch fallback{13, nullptr, second};
    Dispatch swapped{17, second, first};
    if (invoke(nullptr, 3, 7) != -7 || calls != 0) return 1;
    if (invoke(&primary, 3, 7) != 37 || calls != 1) return 2;
    if (invoke(&fallback, 3, 7) != 4 || calls != 2) return 3;
    if (invoke(&swapped, 3, 7) != -4 || calls != 3) return 4;
    return 0;
}
