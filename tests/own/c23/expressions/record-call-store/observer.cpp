extern "C" {
#include "store.h"

int store_implicit(const Provider *);
int store_guarded(Provider *, int);
int store_direct(const Provider *);
int store_alias(const Provider *);
int store_tag(const Provider *, int);
}

namespace {
struct Watch {
    Provider *provider;
    Record object;
};

int calls;
int last_kind;
const void *last_context;
unsigned long last_count;
unsigned long last_size;
unsigned long last_stamp;

void remember(int kind, Watch *watch, unsigned long count, unsigned long size)
{
    ++calls;
    last_kind = kind;
    last_context = watch;
    last_count = count;
    last_size = size;
    last_stamp = watch->provider->stamp;
}

bool observed(int count, int kind, const Watch *watch, unsigned long items, unsigned long stamp)
{
    return calls == count && last_kind == kind && last_context == watch && last_count == items &&
           last_size == sizeof(Record) && last_stamp == stamp;
}

int cpp_store(const Provider *provider)
{
    Record *pending;
    pending = static_cast<Record *>(provider->allocate(provider->context, 7, sizeof(Record)));
    return 43;
}
}

extern "C" void *capture(void *context, unsigned long count, unsigned long size)
{
    auto *watch = static_cast<Watch *>(context);
    remember(1, watch, count, size);
    return &watch->object;
}

extern "C" void *capture_null(void *context, unsigned long count, unsigned long size)
{
    auto *watch = static_cast<Watch *>(context);
    remember(2, watch, count, size);
    return nullptr;
}

extern "C" void *acquire_direct(void *context, unsigned long count, unsigned long size)
{
    auto *watch = static_cast<Watch *>(context);
    remember(3, watch, count, size);
    return &watch->object;
}

int main()
{
    static_assert(sizeof(Record) == 24);
    Provider provider{29, capture, nullptr, 17};
    Watch watch{&provider, {2, 19, 23}};
    provider.context = &watch;
    if (store_implicit(&provider) != 31 || !observed(1, 1, &watch, 1, 17))
        return 1;
    provider.allocate = capture_null;
    if (store_guarded(&provider, 0) != 37 || !observed(2, 2, &watch, 3, 17) || provider.stamp != 17)
        return 2;
    if (store_guarded(&provider, 1) != 37 || !observed(3, 2, &watch, 3, 0x100000009UL) ||
        provider.stamp != 0x100000009UL)
        return 3;
    if (store_direct(&provider) != 41 || !observed(4, 3, &watch, 5, 0x100000009UL))
        return 4;
    if (cpp_store(&provider) != 43 || !observed(5, 2, &watch, 7, 0x100000009UL))
        return 5;
    provider.allocate = capture;
    if (store_alias(&provider) != 47 || !observed(6, 1, &watch, 1, 0x100000009UL))
        return 6;
    if (store_tag(&provider, 11) != 53 || !observed(7, 1, &watch, 11, 0x100000009UL))
        return 7;
    return 0;
}
