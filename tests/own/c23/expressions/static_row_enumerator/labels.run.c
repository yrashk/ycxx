// N3096 6.2.1, 6.6, 6.7.2.2 and 6.7.10.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int labels(void) {
    static int key = Next;
    static struct Label table[] = {
        {Below, "lo"},
        {First, "hi"},
        {Next, "go"}
    };
    return examine(table, key);
}
