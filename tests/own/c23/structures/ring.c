// WG14 N3096 6.5.2.1, 6.5.16.1. Copy whole records into and out of the ring.
#include "config.h"

struct Event {
    int time;
    int change;
};
struct Ring {
    struct Event slots[3];
    int head;
    int used;
};

static int push(struct Ring *q, struct Event event) {
    if (q->used == 3)
        return 0;
    q->slots[(q->head + q->used) % 3] = event;
    ++q->used;
    return 1;
}

static int pop(struct Ring *q, struct Event *out) {
    if (!q->used)
        return 0;
    *out = q->slots[q->head];
    q->head = (q->head + 1) % 3;
    --q->used;
    return 1;
}

int main(void) {
    struct Ring q = {};
    struct Event event = {0, -8};
    if (pop(&q, &event) || event.change != -8)
        return 101;
    for (int i = 0; i < 3; ++i) {
        event.time = i;
        event.change = -i;
        if (!push(&q, event))
            return 102;
    }
    if (push(&q, event) || !pop(&q, &event) || event.time != 0 || event.change != 0)
        return 103;
    event.time = 3;
    event.change = -3;
    if (!push(&q, event))
        return 104;
    for (int i = 1; i <= 3; ++i)
        if (!pop(&q, &event) || event.time != i || event.change != -i)
            return 105;
    if (pop(&q, &event) || q.used != 0 || q.head != 1)
        return 106;
    return BONUS;
}
