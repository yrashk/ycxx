// N3096 6.2.2, 6.7.2.3, 6.7.10 and 6.9.2. Only the final address initializes the link.
// PEER: observer.cpp
// EXIT: 0
#include "entry.h"
int first = 17;
int second = 31;
struct Entry entry = {.link = &first, .id = -9, .link = &second};
