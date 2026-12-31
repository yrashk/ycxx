// [dcl.init.aggr]. State the final values of both subobjects with explicit braces.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"
Box mixed = {{0, 3}, {0, 4, 5}};
Box braced = {{7, 0}, {11, 13, 0}};
Box flat = {{17, 19}, {23, 29, 31}};
Box patched = {{37, 43}, {0, 0, 0}};
Box replaced = {{53, 0}, {59, 0, 0}};
Box onward = {{0, 61}, {67, 71, 0}};
}
