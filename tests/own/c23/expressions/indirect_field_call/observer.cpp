extern "C" {
#include "api.h"
}

static int calls;
static int last;

extern "C" int difference(int n) {
    ++calls;
    last = n;
    return n - 7;
}

extern "C" int twice(int n) {
    ++calls;
    last = n;
    return n * 2;
}

int main() {
    Route route{23, difference, 29};
    if (invoke(&route, -11) != -18 || calls != 1 || last != -11) return 1;
    if (guarded(&route, 7) != 17 || calls != 2 || last != 7) return 2;
    route.handler = twice;
    if (guarded(&route, 7) != 31 || calls != 3 || last != 7) return 3;
    if (invoke(&route, 19) != 38 || calls != 4 || last != 19) return 4;
    return route.tag != 23 || route.guard != 29 || route.handler != twice;
}
