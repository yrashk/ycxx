#include "api.h"

unsigned long packet_size(void) {
    struct Packet item;
    return sizeof(item);
}

unsigned long label_size(void) {
    struct Label item;
    return sizeof item;
}

void measure(void) {
    Packet item;
    observe(sizeof item);
    {
        const struct Label item = {};
        observe(sizeof(item));
    }
    observe(sizeof(item));
}
