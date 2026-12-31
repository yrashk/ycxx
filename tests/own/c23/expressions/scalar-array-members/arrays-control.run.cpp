// [dcl.init.aggr]. Express the final element values with ordinary C++ lists.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"
Packet partial = {0, {11, 13, 0}, 17};
Packet onward = {0, {0, 19, 23}, 29};
Packet flat = {31, {37, 41, 43}, 47};
Packet replaced = {0, {67, 0, 0}, 71};
Packet patched = {0, {73, 89, 83}, 97};
Group packed = {{127, 0, 211, 251}, 103};
}
