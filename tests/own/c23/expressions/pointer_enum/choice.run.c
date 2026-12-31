// N3096 6.2.1, 6.3.2.3p3, 6.5.15 and 6.7.10p12.
// PEER: observer.cpp
// EXIT: 0
#include "choice.h"

unsigned char *empty(void) {
    unsigned char *selected = Absent;
    return selected;
}
