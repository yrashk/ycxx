extern "C" {
#include "api.h"
int identify_request(Request *);
int classify_request(Request *);
int submit_request(Request *);
}

struct Payload { int unused; };
static_assert(alignof(Payload) == alignof(Snapshot));

static Snapshot *expected;
static int identities;
static int classifications;
static int submissions;
static bool failed;

extern "C" int identify(Snapshot *value)
{
    ++identities;
    if (value != expected)
        return 0;
    return value->serial;
}

extern "C" int classify(int mode)
{
    ++classifications;
    return mode;
}

extern "C" Receipt submit(Snapshot *value, int mode, Notify notify, void *context)
{
    ++submissions;
    if (value != expected || mode != expected->mode || notify || context) {
        failed = true;
        return Deferred;
    }
    ++value->serial;
    return Recorded;
}

int main()
{
    Snapshot samples[] = {{17, -23}, {31, 47}};
    Request request{71, nullptr};
    int count = 0;
    for (Snapshot &sample : samples) {
        ++count;
        expected = &sample;
        int serial = sample.serial;
        int mode = sample.mode;
        auto *opaque = reinterpret_cast<Payload *>(&sample);
        request.payload = opaque;
        if (identify_request(&request) != serial || identities != count)
            return 1;
        if (classify_request(&request) != mode || classifications != count)
            return 2;
        if (submit_request(&request) != 59 || submissions != count || failed)
            return 3;
        if (sample.serial != serial + 1 || sample.mode != mode ||
            request.sequence != 71 || request.payload != opaque)
            return 4;
    }
    return 0;
}
