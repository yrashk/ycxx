#include "api.h"

int connect(struct Link *prior, int *data)
{
    struct Link link = {.tail = 5, .next = prior, data, 19};
    return inspect(&link);
}

int clear(struct Link *prior)
{
    struct Link link = {.next = prior, .tag = 7, .next = nullptr};
    return inspect(&link);
}
