// [dcl.init.aggr] and [conv.integral]. Initialize the child as a separate aggregate.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int cross(int n) {
    Packet packet{0, {11, static_cast<unsigned char>(n), 17}, 23};
    return inspect(&packet);
}

int patch(int n) {
    Packet packet{29, {31, static_cast<unsigned char>(n), 37}, 41};
    return inspect(&packet);
}

int replace(int n) {
    Packet packet{43, {n, 0, 0}, 61};
    return inspect(&packet);
}
}
