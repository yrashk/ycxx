// N3096 6.3.2.1, 6.5.2.3, 6.5.2.4 and 6.5.3.1. Each result precedes the next update.
// PEER: observer.cpp
// EXIT: 0
#include "machine.h"

int measure(struct Machine *m) {
    int a = m->runs++;
    int b = ++m->runs;
    int c = m->runs--;
    int d = --m->runs;
    return 1000 * a + 100 * b + 10 * c + d;
}

int advance(struct Machine *m) {
    ++m->runs;
    m->runs++;
    --m->runs;
    return m->runs;
}
