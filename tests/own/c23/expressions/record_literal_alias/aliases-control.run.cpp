// [dcl.typedef], [dcl.init.aggr] and [expr.call]. Pass the addresses of named objects.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int submit_samples(int n) {
    Measurement sample{17, n};
    Threshold limit{n, -31};
    return inspect(&sample, &limit);
}

int tagged(int n) {
    return Sample{23, n}.value;
}

int tagless(int n) {
    return Limit{n, 0}.channel;
}
}
