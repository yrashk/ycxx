extern "C" {
#include "api.h"
}

int main() {
    unsigned char storage[9] = {};
    Buffer b{13, storage, {}, 37};
    if (raw(&b) != storage || offset(&b, 0) != storage) return 1;
    if (offset(&b, 9) != storage + 9) return 2;
    unsigned char *external = select_bytes(&b, 4, 1);
    if (external != storage + 4) return 3;
    *external = 41;
    b.data = nullptr;
    unsigned char *local = select_bytes(&b, 3, 0);
    if (local != b.bytes || raw(&b) != nullptr) return 4;
    *local = 53;
    if (storage[4] != 41 || b.bytes[0] != 53) return 5;
    return b.before != 13 || b.after != 37;
}
