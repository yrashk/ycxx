extern "C" {
#include "dispatch.h"

int through_callback(const Dispatch *, unsigned long, unsigned long);
int through_direct(const Dispatch *, unsigned long, unsigned long);
int shadowed(const Dispatch *, int);

#define through_callback cpp_through_callback
#define through_direct cpp_through_direct
#define shadowed cpp_shadowed
#include "dispatch.run.c"
#undef shadowed
#undef through_direct
#undef through_callback
}

namespace {
int calls;
const void *last_context;
unsigned long last_first;
unsigned long last_second;

void remember(const void *context, unsigned long first, unsigned long second)
{
    ++calls;
    last_context = context;
    last_first = first;
    last_second = second;
}

bool matches(int count, const void *context, unsigned long first, unsigned long second)
{
    return calls == count && last_context == context && last_first == first && last_second == second;
}
}

extern "C" int capture(const void *context, unsigned long first, unsigned long second)
{
    remember(context, first, second);
    return 113;
}

extern "C" int deliver(const void *context, unsigned long product, unsigned long size)
{
    remember(context, product, size);
    return 127;
}

int main()
{
    static_assert(sizeof(Sample) == 24);
    constexpr unsigned long factor = 0x100000005UL;
    constexpr unsigned long product = 0x1100000055UL;
    int payload = 37;
    Dispatch table{39, capture, &payload};
    if (through_callback(&table, factor, 17UL) != 113 || !matches(1, &payload, 24, product))
        return 1;
    if (through_direct(&table, factor, 17UL) != 127 || !matches(2, &payload, product, 24))
        return 2;
    if (shadowed(&table, -91) != 113 || !matches(3, &payload, sizeof(int), 9))
        return 3;
    if (cpp_through_callback(&table, factor, 17UL) != 113 || !matches(4, &payload, 24, product))
        return 4;
    if (cpp_through_direct(&table, factor, 17UL) != 127 || !matches(5, &payload, product, 24))
        return 5;
    if (cpp_shadowed(&table, -91) != 113 || !matches(6, &payload, sizeof(int), 9))
        return 6;
    return 0;
}
