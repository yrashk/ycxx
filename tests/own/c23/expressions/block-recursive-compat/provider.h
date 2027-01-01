#include "api.h"

int self_link(struct Node *source, int n)
{
    struct Node { struct Node *next; int key; };
    struct Node *local = 0;
    local = source;
    local->key = n;
    return source->key;
}

int mutual_link(struct Left *source, int n)
{
    struct Left;
    struct Right;
    struct Left { struct Right *peer; int number; };
    struct Right { struct Left *owner; int weight; };
    struct Left *local = 0;
    const struct Left *view = source;
    local = source;
    local->number = n;
    return view->number;
}
