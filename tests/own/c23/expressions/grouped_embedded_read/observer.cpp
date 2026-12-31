extern "C" {
#include "api.h"
}

struct Opaque { int unused; };
static_assert(alignof(Panel) == alignof(Opaque));

int main() {
    Panel first{7, {11, 0}, 13};
    Panel second{19, {0, -23}, 29};
    Handle handle{reinterpret_cast<Opaque *>(&first)};
    if (read_value(&first) != 0 || active(&handle) != 17) return 1;
    handle.data = reinterpret_cast<Opaque *>(&second);
    if (read_value(&second) != -23 || active(&handle) != 31) return 2;
    second.inner.value = 0;
    if (active(&handle) != 17) return 3;
    return second.before != 19 || second.inner.tag != 0 || second.after != 29;
}
