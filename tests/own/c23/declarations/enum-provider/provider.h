#include "api.h"

Reading inspect(const struct Tank *tank) {
    if (tank->pressure) return running;
    return stalled;
}
State inspect(const struct Tank *);

Level measure(int value) {
    if (value == 0) return empty;
    if (value == 60) return full;
#ifdef __cplusplus
    return static_cast<Level>(value);
#else
    return value;
#endif
}
Amount measure(int);

State decode(int value) {
#ifdef __cplusplus
    return static_cast<State>(value);
#else
    return value;
#endif
}
Reading decode(int);
