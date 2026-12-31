#include "api.h"

int round_trip(int input) {
    Delivery value;
#ifdef __cplusplus
    value = static_cast<Delivery>(input);
#else
    value = input;
#endif
    return value;
}

Outcome route(int enabled) {
    Outcome status;
    status = enabled ? Sent : Dropped;
    return status;
}

int nested(int enabled) {
    Outcome status;
    status = Dropped;
    {
        Delivery status;
        status = enabled ? Sent : Dormant;
        if (status != (enabled ? 29 : 0)) return 1;
    }
    return status;
}
