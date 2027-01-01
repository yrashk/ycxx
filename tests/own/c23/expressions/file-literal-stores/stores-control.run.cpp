// [expr.ref] and [expr.ass]. Use a named static object for the initial target.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"
static Entry initial = {3, 7};
Entry *active = &initial;

int store_value(int n)
{
    active->value = n;
    return active->value;
}

int store_key(int n)
{
    external->key = n;
    return external->key;
}

int retained()
{
    return active->value;
}
}
