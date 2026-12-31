#include "api.h"

int build(int *data, struct Node *next)
{
    struct Node node = {data, next, data, 13};
    return inspect(&node);
}

int partial(int *data)
{
    struct Node node = {data, nullptr};
    return inspect(&node);
}
