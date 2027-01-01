// [dcl.init.aggr], [conv.func] and [basic.start.static]. Each pointer has its own storage.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

static int retreat(int n) { return n - 17; }

Handler direct{23, advance, 11};
Handler omitted{0, nullptr, 31};
Handler empty{7, nullptr, 0};
Handler cleared{0, nullptr, 19};
Handler replaced{-3, &retreat, 29};
}
