extern "C" {
#include "api.h"
}

static int calls;
static int last;

extern "C" Status run(int x) {
    ++calls;
    last = x;
    return x < 0 ? Bad : Good;
}

int main() {
    if (success(11) != 1 || calls != 1 || last != 11)
        return 1;
    if (success(-4) != 0 || calls != 2 || last != -4)
        return 2;
    if (failure(-13) != 1 || calls != 3 || last != -13)
        return 3;
    if (failure(7) != 0 || calls != 4 || last != 7)
        return 4;
    return 0;
}
