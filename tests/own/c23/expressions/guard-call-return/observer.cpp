extern "C" {
#define return_after_void cxx_return_after_void
#define return_after_int cxx_return_after_int
#define return_after_lookup cxx_return_after_lookup
#include "guards.h"
#undef return_after_void
#undef return_after_int
#undef return_after_lookup

int return_after_void(int, int, int);
int return_after_int(int, int, int);
int return_after_lookup(int, int);
}

static unsigned calls;
static unsigned kinds;
static int previous_value = -999;
static Ticket ticket{97};

extern "C" {
void note_void(int *value, int code)
{
    ++calls;
    kinds |= 1U;
    previous_value = *value;
    *value = code + 11;
}

int note_int(int *value, int code)
{
    ++calls;
    kinds |= 2U;
    previous_value = *value;
    *value = code - 13;
    return 101;
}

void *find_ticket(int code)
{
    ++calls;
    kinds |= 4U;
    return code ? &ticket : nullptr;
}
}

static bool observed(unsigned count, unsigned kind, int before = -999)
{
    const bool correct = calls == count && kinds == kind && previous_value == before;
    calls = 0;
    kinds = 0;
    previous_value = -999;
    return correct;
}

int main()
{
    decltype(&return_after_void) void_cases[]{return_after_void, cxx_return_after_void};
    for (auto guard : void_cases) {
        if (guard(0, 17, 23) != 71 || !observed(0, 0))
            return 1;
        if (guard(-1, 17, -7) != 4 || !observed(1, 1, 17))
            return 2;
    }

    decltype(&return_after_int) int_cases[]{return_after_int, cxx_return_after_int};
    for (auto guard : int_cases) {
        if (guard(1, 19, -31) != -73 || !observed(0, 0))
            return 3;
        if (guard(0, 19, 31) != 18 || !observed(1, 2, 19))
            return 4;
    }

    decltype(&return_after_lookup) lookup_cases[]{return_after_lookup, cxx_return_after_lookup};
    for (auto guard : lookup_cases) {
        if (guard(-5, 3) != 79 || !observed(1, 4))
            return 5;
        if (guard(-5, 0) != 11 || !observed(2, 5, -5))
            return 6;
    }
    return 0;
}
