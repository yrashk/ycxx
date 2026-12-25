#include "packet.h"

int filled(void) {
    struct Packet p = {Ready, {5}, {-13, 17}, 29};
    return inspect(&p, 1);
}

int partial(void) {
    struct Packet p = {Idle, {-2}, {41}};
    return inspect(&p, 2);
}
