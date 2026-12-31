extern "C" {
#include "api.h"
}

static Link anchor = {};
static int value = 11;
static int calls;

extern "C" int inspect(Link *link)
{
    ++calls;
    if (calls == 1) {
        if (link->tag || link->next != &anchor || link->value != &value || link->tail != 19) return 1;
        link->next->tag = 23;
        *link->value = -31;
        return 0;
    }
    return link->tag != 7 || link->next || link->value || link->tail;
}

int main()
{
    if (connect(&anchor, &value) || calls != 1 || anchor.tag != 23 || value != -31) return 1;
    return clear(&anchor) || calls != 2 || anchor.tag != 23 || value != -31;
}
