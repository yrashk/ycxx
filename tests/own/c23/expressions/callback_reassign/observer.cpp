extern "C" {
#include "api.h"
}

static int history;

extern "C" int adjust(int n) {
    history = history * 10 + 1;
    return n - 9;
}

extern "C" int twice(int n) {
    history = history * 10 + 2;
    return n * 2;
}

extern "C" int shift(int n) {
    history = history * 10 + 3;
    return n + 17;
}

int main() {
    const Hooks hooks{41, shift};
    Action original = twice;
    if (use_local(original, &hooks, 13) != 34 || history != 231) return 1;
    history = 0;
    if (use_parameter(original, &hooks, 13) != 42 || history != 132) return 2;
    return original != twice || hooks.step != shift || hooks.marker != 41;
}
