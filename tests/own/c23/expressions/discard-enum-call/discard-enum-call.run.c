// N3096 §§6.3.2.2, 6.5.2.2, 6.8.3. N3220 §§6.3.2.2, 6.5.3.3, 6.8.4.
// PEER: observer.cpp
// EXIT: 0

#include "contracts.h"

int discard_reply(int code)
{
    int observed = code;
    publish_reply(&observed, observed, DispatchStamp);
    return observed;
}

int discard_guarded_reply(int code, int take)
{
    int observed = code;
    if (take) {
        publish_reply(&observed, observed, DispatchStamp);
        return observed;
    }
    return observed;
}
