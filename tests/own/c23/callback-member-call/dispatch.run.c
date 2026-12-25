// N3096 6.5.2.2 and N3220 6.5.3.3, calls through a function pointer.
// PEER: observer.cpp
// EXIT: 0

#include "dispatch.h"

int invoke_selected(const struct DispatchTable *table, int left, int right)
{
    if (table == 0 || !table->selected)
        return -31;
    return table->selected(right, Accent, left);
}

int invoke_alternate(struct DispatchTable *const table, int value)
{
    return table->alternate(value, 17, 23);
}

int invoke_early(const struct DispatchTable *table, int value)
{
    int saved = value;
    if (value)
        return table->alternate(saved, 29, 31);
    return 7;
}
