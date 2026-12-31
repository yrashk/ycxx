#include "records.h"
#include "api.h"

int onward(int n)
{
    struct Point point = {.x = n, 13, 17};
    return inspect_point(&point);
}

int update(int n)
{
    struct Point point = {19, .x = 23, .y = 29, .x = n, .tail = 31};
    return inspect_point(&point);
}

int sparse(int n)
{
    struct Point point = {.y = n};
    return inspect_point(&point);
}

int select_alias(int n)
{
    struct Entry entry = {.value = 37, .alias = n, 41};
    return inspect_alias(&entry);
}

int select_value(int n)
{
    struct Entry entry = {43, .alias = 47, .value = n, 53};
    return inspect_value(&entry);
}
