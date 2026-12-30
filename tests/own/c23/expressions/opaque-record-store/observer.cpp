extern "C" {
#include "store.h"

int publish_callback(Holder *, int);
int publish_guarded(Holder *, int);

#define publish_callback cpp_publish_callback
#define publish_guarded cpp_publish_guarded
#include "store.run.c"
#undef publish_guarded
#undef publish_callback
}

struct Opaque {
    unsigned long marker;
};

static Record object{73};
static Opaque sentinel{97};
static Holder *observed_holder;
static Opaque *previous_state;
static unsigned calls;
static int last_code;
static bool saw_previous;

static void *acquire(int code)
{
    ++calls;
    last_code = code;
    saw_previous = observed_holder->state == previous_state;
    return code == 0 ? nullptr : &object;
}

extern "C" void *acquire_direct(int code)
{
    return acquire(code);
}

extern "C" void *acquire_callback(int code)
{
    return acquire(code);
}

static bool observe(decltype(&publish_callback) publish, int code, int status, bool skipped = false)
{
    Holder holder{13, acquire_callback, &sentinel, 0x100000013UL};
    observed_holder = &holder;
    previous_state = holder.state;
    calls = 0;
    saw_previous = false;
    if (publish(&holder, code) != status || calls != 1 || last_code != code || !saw_previous ||
        holder.prefix != 13 || holder.acquire != acquire_callback || holder.suffix != 0x100000013UL)
        return false;
    if (skipped)
        return holder.state == &sentinel;
    if (code == 0)
        return holder.state == nullptr;
    return reinterpret_cast<Record *>(holder.state) == &object;
}

int main()
{
    static_assert(alignof(Record) == alignof(Opaque));
    decltype(&publish_callback) callbacks[]{publish_callback, cpp_publish_callback};
    for (auto publish : callbacks) {
        if (!observe(publish, 7, 31) || !observe(publish, 0, 31))
            return 1;
    }
    decltype(&publish_guarded) guarded[]{publish_guarded, cpp_publish_guarded};
    for (auto publish : guarded) {
        if (!observe(publish, 11, 43) || !observe(publish, 0, 43) || !observe(publish, -1, 43, true))
            return 2;
    }
    return 0;
}
