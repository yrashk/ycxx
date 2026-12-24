// N3220 6.5.3.2, 6.5.17.2, 6.7.11, 6.8.5.2 and 6.8.7.5.
// PEER: early-observer.cpp
// EXIT: 0
#include "state.h"

State *pick(State *left, State *right, int code)
{
    int low = -3, high = 7, keys[3];
    keys[0] = low;
    keys[2] = high;
    State *a = left, *b = right;
    if (code == keys[0]) return a;
    if (code == keys[2]) return b;
    State *none = 0;
    return none;
}
