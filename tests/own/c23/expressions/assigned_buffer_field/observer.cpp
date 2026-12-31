extern "C" {
#include "api.h"
}

static unsigned char sentinel;
static unsigned char storage[32];
static Buffer *active;
static unsigned long requested;
static int calls;
static int checks;
static bool failed;

extern "C" void prepare(Buffer *r, unsigned long length) {
    if (active || length != requested)
        failed = true;
    active = r;
    r->data = &sentinel;
    r->length = length;
}

extern "C" void *allocate(unsigned long length) {
    ++calls;
    if (!active || active->data != &sentinel || active->length != length ||
        length != requested || calls != checks + 1)
        failed = true;
    return length <= sizeof storage ? storage : nullptr;
}

extern "C" int inspect(Buffer *r, int branch) {
    ++checks;
    unsigned char *expected = requested <= sizeof storage ? storage : nullptr;
    if (calls != checks || active != r || r->length != requested || r->data != expected)
        failed = true;
    active = nullptr;
    return branch;
}

int main() {
    requested = 49;
    if (null_left(requested) != 17 || failed || checks != 1)
        return 1;
    requested = 12;
    if (null_left(requested) != 23 || failed || checks != 2)
        return 2;
    requested = 32;
    if (null_right(requested) != 31 || failed || checks != 3)
        return 3;
    requested = 33;
    if (null_right(requested) != 43 || failed || checks != 4)
        return 4;
    return calls != 4;
}
