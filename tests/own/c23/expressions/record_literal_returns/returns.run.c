// N3096 6.5.2.5, 6.7.10 and 6.8.6.4. Return the initialized record by value.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

struct Interval interval(int n) {
    return (struct Interval){-11, n};
}

struct Report report(void) {
    return (struct Report){};
}
