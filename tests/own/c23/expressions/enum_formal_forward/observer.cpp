extern "C" {
#include "api.h"
}

static int commands;
static int speeds;
static Speed last;

extern "C" int accept_command(Command command) {
    ++commands;
    return command == Stop ? -43 : command == Go ? 53 : 0;
}

extern "C" void record_speed(Speed speed) {
    ++speeds;
    last = speed;
}

int main() {
    if (relay(Stop) != -43 || commands != 1) return 1;
    if (relay(Go) != 53 || commands != 2) return 2;
    announce(Fast);
    if (speeds != 1 || last != Fast) return 3;
    announce(Slow);
    return speeds != 2 || last != Slow;
}
