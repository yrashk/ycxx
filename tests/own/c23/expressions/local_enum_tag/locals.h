#include "api.h"

int initialized(int Phase) {
    enum Phase state = Phase ? Active : Halted;
    return state;
}

int assigned(int run) {
    enum Phase state;
    state = run ? Active : Idle;
    return state;
}

int preserved(void) {
    const enum Phase state = Halted;
    {
        enum Phase state = Active;
        if (state != Active) return 1;
    }
    return state;
}
