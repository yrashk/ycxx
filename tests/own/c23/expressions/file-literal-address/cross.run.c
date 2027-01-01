// N3096 6.2.2 and 6.5.2.5. The same header expansion in another file creates a separate object.
// PEER: cross-peer.c
// EXIT: 0
#include "cell.h"
int *left = CELL;
