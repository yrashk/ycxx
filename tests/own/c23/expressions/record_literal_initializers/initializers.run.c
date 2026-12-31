// N3096 6.2.4, 6.5.2.5 and 6.7.10. Each declarator initializes a separate object.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int combine(int n) {
    struct Point a = (struct Point){n, 2}, b = (struct Point){.y = 5};
    return a.x + b.y;
}

int separate(int n) {
    struct Point a = (struct Point){17, n}, b = (struct Point){.x = -9,};
    b.y = 31;
    return a.y - b.x;
}

int fixed(int n) {
    const struct Point p = (Coordinate){.y = n};
    return p.y - p.x;
}
