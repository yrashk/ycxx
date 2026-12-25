#include "packet.h"

int inspect(struct Packet *p, int mode) {
    if (mode == 1)
        return p->kind != Ready || p->data.number != 5 || p->bounds.first != -13 ||
               p->bounds.second != 17 || p->tail != 29;
    if (mode == 2)
        return p->kind != Idle || p->data.number != -2 || p->bounds.first != 41 ||
               p->bounds.second != 0 || p->tail != 0;
    if (mode == 3)
        return p->kind != Ready || p->data.number != 0 || p->bounds.first != 0 ||
               p->bounds.second != 0 || p->tail != 0;
    return 1;
}
