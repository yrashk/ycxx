// [dcl.init.aggr]. C++ designators appear in member order.
#include "entry.h"
int prior = 41;
Entry empty = {};
Entry ordered = {13, 2U, 0, 0};
Entry linked = {.key = -3, .flags = 4U, .stamp = 5UL, .link = &prior};
