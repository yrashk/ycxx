extern "C" {
#include "api.h"
}

static unsigned char data[6] = {3, 5, 7, 11, 13, 17};
static int token;
static int calls;
static int expected;

extern "C" int visit(void *address, int index, void *ctx) {
    ++calls;
    if (ctx != &token || index != expected || address != data + expected) return -1;
    if (index == 6) return 43;
    unsigned char *slot = static_cast<unsigned char *>(address);
    int old = *slot;
    *slot = 37;
    return old;
}

int main() {
    expected = 3;
    if (invoke(visit, data, 3, &token) != 11 || calls != 1 || data[3] != 37) return 1;
    expected = 1;
    if (indirect(visit, data, 1, &token) != 5 || calls != 2 || data[1] != 37) return 2;
    expected = 6;
    if (indirect(visit, data, 6, &token) != 43 || calls != 3) return 3;
    return data[0] != 3 || data[2] != 7 || data[4] != 13 || data[5] != 17;
}
