#include "api.h"

Result transition(int flags) {
    Result state = OK;
    state = (flags & 1) ? MORE : BAD;
    return state;
}

int shadow(int input) {
    Status state = OK;
    state = BAD;
    {
        Result state = OK;
        state = input ? MORE : OK;
        if (state != (input ? 19 : 0)) return 1;
    }
    return state != -13;
}

int replace(int input) {
    Result state = MORE;
#ifdef __cplusplus
    state = static_cast<Result>(input);
#else
    state = input;
#endif
    return state;
}
