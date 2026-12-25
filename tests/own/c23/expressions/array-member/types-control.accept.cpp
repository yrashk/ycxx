// [conv.array], [expr.ref], [expr.sizeof] and [expr.unary.op].
#include "buffer.h"
static_assert(sizeof(Buffer::items) == 3 * sizeof(int));
int probe(Buffer *p)
{
    int *first = p->items;
    const int *read = p->frozen;
    int (*whole)[3] = &p->items;
    return first == &(*whole)[0] && read == &p->frozen[0];
}
