extern "C" {
#include "api.h"
}

struct Hidden { int unused; };
static_assert(alignof(Hidden) == alignof(Channel));
static Channel first{23, Lost, -11};

int main() {
    Channel second{-11, Ready, 23};
    Handle h{73, reinterpret_cast<Hidden *>(&first)};
    if (is_ready(&h) != 37 || still_live(&h) != 43) return 1;
    first.phase = Waiting;
    if (is_ready(&h) != 37 || still_live(&h) != 41) return 2;
    h.link = reinterpret_cast<Hidden *>(&second);
    if (is_ready(&h) != 31 || still_live(&h) != 41) return 3;
    return h.number != 73 || h.link != reinterpret_cast<Hidden *>(&second) ||
           first.phase != Waiting || second.phase != Ready;
}
