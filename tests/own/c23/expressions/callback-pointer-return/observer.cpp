extern "C" {
#define callback_unit cxx_callback_unit
#define callback_product cxx_callback_product
#define direct_product cxx_direct_product
#include "returns.h"
#undef callback_unit
#undef callback_product
#undef direct_product

void *callback_unit(const AllocationState *);
void *callback_product(const AllocationState *, int, unsigned long, unsigned long);
void *direct_product(const AllocationState *, int, unsigned long, unsigned long);
}

static int context;
static int indirect_result;
static int direct_result;
static unsigned calls;
static void *context_seen;
static unsigned long count_seen;
static unsigned long amount_seen;

static void observe(void *value, unsigned long count, unsigned long amount)
{
    ++calls;
    context_seen = value;
    count_seen = count;
    amount_seen = amount;
}

extern "C" {
static void *record_indirect_allocate(void *value, unsigned long count, unsigned long amount)
{
    observe(value, count, amount);
    return value ? &indirect_result : nullptr;
}

void *record_direct_allocate(void *value, unsigned long count, unsigned long amount)
{
    observe(value, count, amount);
    return value ? &direct_result : nullptr;
}
}

static bool saw(void *value, unsigned long count, unsigned long amount)
{
    bool correct = calls == 1 && context_seen == value && count_seen == count && amount_seen == amount;
    calls = 0;
    return correct;
}

int main()
{
    static_assert(sizeof(AllocationUnit) == 24);
    const AllocationState nonnull{37, record_indirect_allocate, &context};
    const AllocationState null{91, record_indirect_allocate, nullptr};

    decltype(&callback_unit) units[]{callback_unit, cxx_callback_unit};
    for (auto unit : units) {
        if (unit(&nonnull) != &indirect_result || !saw(&context, 1UL, 24UL))
            return 1;
        if (unit(&null) != nullptr || !saw(nullptr, 1UL, 24UL))
            return 2;
    }
    decltype(&callback_product) callbacks[]{callback_product, cxx_callback_product};
    for (auto product : callbacks) {
        if (product(&nonnull, -7, 0x100000001UL, 3UL) != &indirect_result ||
            !saw(&context, ~6UL, 0x300000003UL))
            return 3;
        if (product(&nonnull, -1, 0x8000000000000001UL, 2UL) != &indirect_result ||
            !saw(&context, ~0UL, 2UL))
            return 4;
        if (product(&null, 0, 5UL, 7UL) != nullptr || !saw(nullptr, 0UL, 35UL))
            return 5;
    }
    decltype(&direct_product) directs[]{direct_product, cxx_direct_product};
    for (auto product : directs) {
        if (product(&nonnull, -2147483647 - 1, 5UL, 0x100000003UL) != &direct_result ||
            !saw(&context, 0xffffffff80000000UL, 0x50000000fUL))
            return 6;
        if (product(&null, 11, 3UL, 7UL) != nullptr || !saw(nullptr, 11UL, 21UL))
            return 7;
    }
    return 0;
}
