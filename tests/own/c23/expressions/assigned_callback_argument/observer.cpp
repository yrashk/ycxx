extern "C" {
#include "api.h"
}

static int calls;
static int arguments[3];

extern "C" int triple(int value) {
    if (calls < 3) arguments[calls] = value;
    ++calls;
    return 3 * value;
}

int main() {
    if (forward(triple, -11) != -33 || calls != 1 || arguments[0] != -11) return 1;
    if (skipped(triple) != 43 || calls != 1) return 2;
    if (replace(triple, 19, -5) != 72 || calls != 3) return 3;
    return arguments[1] != 19 || arguments[2] != -5;
}
