// N3096 6.5.2.2 and 6.5.3.4, N3220 6.5.3.3 and 6.5.4.4.
// PEER: observer.cpp
// EXIT: 0

#include "dispatch.h"

int through_callback(const struct Dispatch *table, unsigned long items, unsigned long width)
{
    return table->visit(table->context, sizeof(Sample), items * width);
}

int through_direct(const struct Dispatch *table, unsigned long items, unsigned long width)
{
    return deliver(table->context, items * width, sizeof(Sample));
}

int shadowed(const struct Dispatch *table, int Sample)
{
    return table->visit(table->context, sizeof(Sample), 9UL);
}
