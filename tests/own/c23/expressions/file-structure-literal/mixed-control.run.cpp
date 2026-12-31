// [basic.stc.static] and [dcl.init.aggr]. Give each object a separate name.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

static Sample a = {7, -13, 19};
static Reading b = {7, -13, 19};
static Sample c = {29, 31, 0};
static Reading d = {};

extern "C" {
Sample *left = &a;
Reading *right = &b;
const Sample *view = &c;
Reading *empty = &d;
}
