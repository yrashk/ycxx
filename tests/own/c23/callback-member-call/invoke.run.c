// N3096 6.5.2.3p4 and 6.5.2.2p1-2. Each call reads the current callback.
// PEER: reselect.c
#include "table.h"

int invoke(const Table *table, int input) {
    return table->callback(input);
}
