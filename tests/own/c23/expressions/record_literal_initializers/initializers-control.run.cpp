// [dcl.init.aggr], [dcl.decl] and [basic.stc.auto].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int combine(int n) {
    Point a = Point{n, 2}, b = Point{0, 5};
    return a.x + b.y;
}

int separate(int n) {
    Point a = Point{17, n}, b = Point{-9, 0};
    b.y = 31;
    return a.y - b.x;
}

int fixed(int n) {
    const Point p = Coordinate{0, n};
    return p.y - p.x;
}
}
