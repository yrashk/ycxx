#include "api.h"

int fail_channel(struct Channel *p) {
    return (p->status = Broken);
}

int open_channel(struct Channel *p) {
    return (p->status = Ready);
}

int adjusted_status(struct Channel *p, int adjustment) {
    return (p->status = Broken) + adjustment;
}

int choose_status(struct Channel *p, int enabled) {
    return enabled ? (p->status = Ready) : (p->status = Idle);
}
