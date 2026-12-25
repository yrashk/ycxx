// N3220 6.3.1.8, 6.5.3.4 and 6.5.17.3. Division uses unsigned arithmetic before conversion back to int.
// PEER: observer.cpp
// EXIT: 0
#include "machine.h"

int add(struct Machine *m, int input) {
    m->total += input;
    return m->total;
}

int halve(struct Machine *m) {
    return (*m).total /= 2U;
}
