extern "C" {
#include "api.h"
}

static int sends;
static int decisions;
static Action last;

extern "C" void send(Action action) {
    ++sends;
    last = action;
}

extern "C" Decision decide(Action action) {
    ++decisions;
    last = action;
    return action == Finish ? Accepted : Rejected;
}

int main() {
    dispatch(3);
    if (sends != 1 || decisions != 0 || last != Resume) return 1;
    if (request(0) != -29 || decisions != 1 || last != Hold) return 2;
    if (request(11) != 17 || decisions != 2 || last != Finish) return 3;
    dispatch(0);
    return sends != 2 || decisions != 2 || last != Hold;
}
