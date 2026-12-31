// [dcl.init.aggr], [basic.stc.auto] and [conv.prom]. Each jump reuses a named object.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int compare(int n) {
    Point full{-19, n, 37,};
    Point partial{n,};
    return compare_points(&full, &partial);
}

int repeat(int n) {
    Point point{};
again:
    point = Point{n, {}, -7};
    inspect_point(&point);
    n = n - 1;
    if (n > 0) goto again;
    return n;
}

int convert(unsigned char byte) {
    return Point{11, byte}.y;
}
}
