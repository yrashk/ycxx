// [dcl.init.aggr] and [class.union]. Give the first member its final value explicitly.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"

Count cleared = {0};
Count signed_count = {-37};
Count selected = {19};
Count revised = {29};
Byte compact = {static_cast<unsigned char>(-2)};
}
