extern "C" {
#include "api.h"
}

static int calls;
static int argument;

extern "C" Reply fetch(int value) {
    ++calls;
    argument = value;
    return value < 0 ? Retry : Complete;
}

int main() {
    if (ordinary(-5) != -37 || calls != 1 || argument != -5) return 1;
    if (constant(41) != 23 || calls != 2 || argument != 41) return 2;
    if (constant(-13) != -37 || calls != 3 || argument != -13) return 3;
    return ordinary(53) != 23 || calls != 4 || argument != 53;
}
