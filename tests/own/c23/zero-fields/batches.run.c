// N3096 6.2.4, 6.7.2.1, 6.7.6.2 and 6.7.10. Empty and omitted arrays initialize each element.
// PEER: observer.cpp
// EXIT: 0
#include "batch.h"

struct Batch blank = {};
struct Batch partial = {.code = -7, .stamp = 0x10000000BUL};
struct Batch selected = {.entries = {}, .lanes = {}, .slots = {}, .stamp = 31UL};
struct Batch positional = {19, {}, {}, {}, 0x800000001UL,};
