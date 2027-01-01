// [conv.qual] and [class.mem]. Use the same class declarations on both sides.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int self_link(Node *source, int n)
{
    Node *local = nullptr;
    local = source;
    local->key = n;
    return source->key;
}

int mutual_link(Left *source, int n)
{
    Left *local = nullptr;
    const Left *view = source;
    local = source;
    local->number = n;
    return view->number;
}
}
