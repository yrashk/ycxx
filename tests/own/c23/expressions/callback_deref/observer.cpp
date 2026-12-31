extern "C" {
#include "api.h"
}

static int calls;
static int last;

extern "C" int subtract(int n) {
    ++calls;
    last = n;
    return n - 7;
}

extern "C" int multiply(int n) {
    ++calls;
    last = n;
    return n * 3;
}

int main() {
    if (apply(subtract, -13) != -20 || calls != 1 || last != -13) return 1;
    if (apply(multiply, 19) != 57 || calls != 2 || last != 19) return 2;
    if (branch(subtract, 7) != 31 || calls != 3 || last != 7) return 3;
    return branch(subtract, 2) != 47 || calls != 4 || last != 2;
}
