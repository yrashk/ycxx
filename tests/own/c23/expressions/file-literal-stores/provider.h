#include "api.h"

struct Entry *active = &(struct Entry){3, 7};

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

int retained(void)
{
    return active->value;
}
