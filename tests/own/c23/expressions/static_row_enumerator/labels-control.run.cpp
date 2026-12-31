// [dcl.enum], [dcl.init.aggr] and [conv.integral].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int labels(void) {
    static int key = Next;
    static Label table[] = {
        {static_cast<unsigned>(Below), "lo"},
        {First, "hi"},
        {Next, "go"}
    };
    return examine(table, key);
}
}
