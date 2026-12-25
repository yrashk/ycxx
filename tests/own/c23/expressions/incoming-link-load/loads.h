#include "links.h"

int matches(struct Node **link, struct Node *expected)
{
    struct Node *node = *link;
    return node == expected;
}

int views(const Entry *const *link, const Entry *expected)
{
    const struct Node *node = *link;
    return node == expected;
}

int pending(Opaque **link, Opaque *expected)
{
    Opaque *node = *link;
    return node == expected;
}
