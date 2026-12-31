// [dcl.init.aggr], [stmt.return] and [dcl.link]. Return a value-initialized array member.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

struct Interval interval(int n) {
    return Interval{-11, n};
}

struct Report report(void) {
    return Report{};
}
}
