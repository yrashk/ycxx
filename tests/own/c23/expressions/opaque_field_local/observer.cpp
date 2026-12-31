extern "C" {
#include "api.h"
}

struct Opaque { int unused; };
static_assert(alignof(Opaque) == alignof(State));
static State *expected;
static int calls;

extern "C" int inspect(const State *state) {
    ++calls;
    return state == expected;
}

int main() {
    State first{7, -13};
    State second{11, 29};
    Session session{37, reinterpret_cast<Opaque *>(&first)};
    expected = &first;
    if (!recover(&session) || calls != 1 || read_count(&session) != -13) return 1;
    session.payload = reinterpret_cast<Opaque *>(&second);
    expected = &second;
    if (!recover(&session) || calls != 2 || read_count(&session) != 29) return 2;
    return session.serial != 37 || session.payload != reinterpret_cast<Opaque *>(&second);
}
