// N3096 6.3.2.3p7, 6.5p7, 6.5.2.2–3 and 6.5.4. Only access the original Snapshot.
// N3096 6.3.2.2 and 6.8.3. Discard the receipt while retaining the call.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int identify_request(struct Request *request)
{
    return identify((Snapshot *)request->payload);
}

int classify_request(struct Request *request)
{
    return classify(((Snapshot *)request->payload)->mode);
}

int submit_request(struct Request *request)
{
    submit((Snapshot *)request->payload, ((Snapshot *)request->payload)->mode, 0, 0);
    return 59;
}
