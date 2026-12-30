extern "C" {
#define stored_negated cxx_stored_negated
#define stored_null_left cxx_stored_null_left
#define stored_null_right cxx_stored_null_right
#define incoming_guard cxx_incoming_guard
#include "guards.h"
#undef stored_negated
#undef stored_null_left
#undef stored_null_right
#undef incoming_guard

int stored_negated(int);
int stored_null_left(const GuardProvider *, int);
int stored_null_right(int);
int incoming_guard(const GuardRecord *);
}

static GuardRecord storage{101};
static int code_seen;
static unsigned calls;
static unsigned source_seen;

static void *provide(unsigned source, int code)
{
    ++calls;
    source_seen = source;
    code_seen = code;
    return code == 0 ? nullptr : &storage;
}

extern "C" {
void *provide_guard_record(int code)
{
    return provide(1, code);
}

static void *observe_callback(int code)
{
    return provide(2, code);
}
}

static bool checked(unsigned source, int code)
{
    const bool result = calls == 1 && source_seen == source && code_seen == code;
    calls = 0;
    return result;
}

int main()
{
    const GuardProvider provider{observe_callback};

    decltype(&stored_negated) negations[]{stored_negated, cxx_stored_negated};
    for (auto guard : negations) {
        if (guard(0) != -17 || !checked(1, 0) || guard(-7) != 29 || !checked(1, -7))
            return 1;
    }
    decltype(&stored_null_left) lefts[]{stored_null_left, cxx_stored_null_left};
    for (auto guard : lefts) {
        if (guard(&provider, 0) != 31 || !checked(2, 0) || guard(&provider, 13) != -43 || !checked(2, 13))
            return 2;
    }
    decltype(&stored_null_right) rights[]{stored_null_right, cxx_stored_null_right};
    for (auto guard : rights) {
        if (guard(0) != -59 || !checked(1, 0) || guard(-19) != 47 || !checked(1, -19))
            return 3;
    }
    if (incoming_guard(nullptr) != -61 || incoming_guard(&storage) != 67 ||
        cxx_incoming_guard(nullptr) != -61 || cxx_incoming_guard(&storage) != 67)
        return 4;
    return calls != 0;
}
