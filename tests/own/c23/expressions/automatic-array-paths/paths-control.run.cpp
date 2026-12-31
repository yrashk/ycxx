// [dcl.init.aggr]. Express the final subobjects in order with explicit braces.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"

int flat(int n)
{
    Row row = {3, {5, n, 7}, 11};
    return inspect(&row);
}

int onward(int n)
{
    Row row = {0, {0, n + 1, 13}, 17};
    return inspect(&row);
}

int interrupt(int n)
{
    Row row = {19, {n, 0, 0}, 23};
    return inspect(&row);
}

int replace(int n)
{
    Row row = {0, {n, 0, 0}, 31};
    return inspect(&row);
}

int patch(int n)
{
    Row row = {0, {37, n, 43}, 0};
    return inspect(&row);
}
}
