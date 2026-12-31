#include "api.h"

const struct Gauge *forward(Reading *source) {
    return source;
}

void publish(Reading **slot, Snapshot *next) {
    *slot = next;
}
