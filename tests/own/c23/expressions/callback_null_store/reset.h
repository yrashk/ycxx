#include "api.h"

int clear_zero(struct Slot *p) {
    p->action = 0;
    return p->action == nullptr;
}

int clear_nullptr(struct Slot *p) {
    p->action = nullptr;
    return p->action == 0;
}

int reinstall(struct Slot *p, int n) {
    p->action = replacement;
    return p->action(n);
}
