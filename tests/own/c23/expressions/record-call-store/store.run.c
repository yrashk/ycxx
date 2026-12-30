// N3096 6.3.2.3, 6.5.4, and 6.5.16.1. N3220 6.3.2.3, 6.5.5, and 6.5.17.2.
// PEER: observer.cpp
// EXIT: 0

#include "store.h"

int store_implicit(const struct Provider *provider)
{
    Record *pending;
    pending = provider->allocate(provider->context, 1, sizeof(Record));
    return 31;
}

int store_guarded(struct Provider *provider, int change)
{
    Record *pending;
    if (change) {
        provider->stamp = 0x100000009UL;
    }
    pending = (Entry *)provider->allocate(provider->context, 3, sizeof(Record));
    return 37;
}

int store_direct(const struct Provider *provider)
{
    Record *pending;
    pending = (Record *)acquire_direct(provider->context, 5, sizeof(Record));
    return 41;
}

int store_alias(const struct Provider *provider)
{
    Record *pending;
    pending = (Record *)provider->allocate(provider->context, 1, sizeof(Record));
    return 47;
}

// The parameter hides the typedef but leaves the tag visible.
int store_tag(const struct Provider *provider, int Entry)
{
    Record *pending;
    pending = (struct Entry *)provider->allocate(provider->context, Entry, sizeof(Record));
    return 53;
}
