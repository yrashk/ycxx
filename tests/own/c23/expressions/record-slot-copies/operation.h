#include "box.h"

int put(struct Box *box, int index) {
    struct Pair fresh = {-13, 47};
    box->slots[(box->offset + index++) % 3] = fresh;
    return index;
}

int get(const struct Box *box, struct Pair *out, int index) {
    *out = box->slots[index++];
    return index;
}

int stage(struct Box *box, struct Pair *out) {
    struct Box temp = {};
    temp.slots[1] = box->slots[2];
    box->slots[0] = temp.slots[1];
    *out = temp.slots[2];
    return 0;
}
