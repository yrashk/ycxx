// N3096 6.3.1.1–3, 6.5.2.5 and 6.7.10. Convert each clause to its destination type.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int sample(int n) {
    struct Meter local = {.active = n, -37, .tag = n, .total = n, .letter = 67};
    return compare_meters(&local, &(struct Meter){19, -73, {}, 41, n, 82});
}

int promoted_delta(int n) {
    return (struct Meter){.delta = n}.delta;
}

int promoted_tag(int n) {
    return (struct Meter){.tag = n}.tag;
}

int truth(int n) {
    return (struct Meter){.active = n}.active;
}
