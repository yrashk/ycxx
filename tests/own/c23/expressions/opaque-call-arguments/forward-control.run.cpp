// [expr.reinterpret.cast], [expr.ref], [expr.call] and [stmt.expr].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int identify_request(Request *request)
{
    return identify(reinterpret_cast<Snapshot *>(request->payload));
}

int classify_request(Request *request)
{
    return classify(reinterpret_cast<Snapshot *>(request->payload)->mode);
}

int submit_request(Request *request)
{
    submit(reinterpret_cast<Snapshot *>(request->payload),
           reinterpret_cast<Snapshot *>(request->payload)->mode, nullptr, nullptr);
    return 59;
}
}
