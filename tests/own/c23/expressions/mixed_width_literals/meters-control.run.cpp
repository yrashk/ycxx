// [dcl.init.aggr], [conv.integral] and [conv.bool]. Convert before list initialization.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int sample(int n) {
    Meter local{static_cast<unsigned char>(n), n, static_cast<bool>(n), -37, 0, 67};
    Meter literal{19, -73, {}, 41, static_cast<unsigned short>(n), 82};
    return compare_meters(&local, &literal);
}

int promoted_delta(int n) {
    Meter m{};
    m.delta = static_cast<short>(n);
    return m.delta;
}

int promoted_tag(int n) {
    Meter m{};
    m.tag = static_cast<unsigned char>(n);
    return m.tag;
}

int truth(int n) {
    Meter m{};
    m.active = static_cast<bool>(n);
    return m.active;
}
}
