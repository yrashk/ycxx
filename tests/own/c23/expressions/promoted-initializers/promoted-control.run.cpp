// [class.union.anon] and [dcl.init.aggr]. Name the structure child and switch by assignment.
// PEER: observer.cpp
// EXIT: 0
#include "control.h"
extern "C" {
#include "api.h"

int onward(int n)
{
    Point point = {0, {n, 13}, 17};
    return inspect_point(&point);
}

int update(int n)
{
    Point point = {19, {n, 29}, 31};
    return inspect_point(&point);
}

int sparse(int n)
{
    Point point = {0, {0, n}, 0};
    return inspect_point(&point);
}

int select_alias(int n)
{
    Entry entry = {0, {37}, 41};
    entry.alias = n;
    return inspect_alias(&entry);
}

int select_value(int n)
{
    Entry entry = {43, {n}, 53};
    return inspect_value(&entry);
}
}
