// [basic.stc.static] and [dcl.init.aggr]. Separate named objects with static storage.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

static int a = 13;
static int b = 13;
static Point c = {0, 23};
static Point d = {0, 23};
extern "C" {
int *left = &a;
int *right = &b;
Point *east = &c;
Point *west = &d;
}
