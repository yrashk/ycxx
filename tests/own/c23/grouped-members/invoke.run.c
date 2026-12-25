// N3096 6.5.2.2 and 6.5.2.3. Exercise both field offsets and preserve argument order.
// PEER: observer.cpp
// EXIT: 0
#include "invoke.h"

int invoke(const struct Dispatch *table, int left, int right) {
    if (table == 0) return -7;
    if (!table->selected) return table->alternate(right, left);
    return table->selected(left, right);
}
