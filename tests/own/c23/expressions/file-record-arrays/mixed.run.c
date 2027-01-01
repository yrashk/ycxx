// N3096 6.2.2, 6.7.10 and 6.9.2. A C++ consumer reads both externally linked arrays.
// PEER: observer.cpp
// EXIT: 0
#include "pair.h"

struct P rows[2] = {{11, 13}, {17, 19}};
Pair selected[2] = {[1] = {.y = 29}, [0].x = 23};
