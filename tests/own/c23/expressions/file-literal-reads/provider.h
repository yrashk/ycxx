#include "api.h"

struct Pair *current = &(struct Pair){7, 13};

int direct(void)
{
    return current->value;
}

int copied(void)
{
    const struct Pair *view = current;
    return view->key;
}

int imported(void)
{
    return external->value;
}

int identity(void)
{
    struct Pair *p = current;
    return same(p);
}
