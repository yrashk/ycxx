#include "api.h"

#define CLEAR_READING(p) do { (p)->reading = 0; } while (0)

void write_reading(Gauge *p, int value) {
    (p)->reading = value;
}

Gauge *prepare(int key) {
    Gauge *selected = select_gauge(key);
    if (selected)
        CLEAR_READING(selected);
    return selected;
}
