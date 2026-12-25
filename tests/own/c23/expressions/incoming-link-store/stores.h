#include "links.h"

int install(struct Node **link, Entry *item) {
    *link = item;
    return 1;
}

int publish(const Entry **link, Entry *item) {
    *link = item;
    return 2;
}

int defer(Opaque **link, Opaque *item) {
    *link = item;
    return 3;
}

int clear_entry(Entry **link) {
    *link = 0;
    return 4;
}

int clear_pending(Opaque **link) {
    *link = nullptr;
    return 5;
}
