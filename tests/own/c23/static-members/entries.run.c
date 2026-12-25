// N3096 6.2.4, 6.6, 6.7.10 and 6.9.2. Positions resume after the most recent designator.
// PEER: observer.cpp
// EXIT: 0
#include "entry.h"

int prior = 41;
struct Entry vacant = {};
struct Entry ordered = {13, 2U, 0, 0,};
struct Entry resumed = {.stamp = 0x100000009UL, .key = -7, 0x80000001U,};
struct Entry linked = {.link = &prior, .flags = 3U + 4U};
struct Entry cleared = {.link = nullptr, .stamp = 11UL};
