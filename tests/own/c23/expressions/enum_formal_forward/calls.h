#include "api.h"

int relay(Command command) {
    return accept_command(command);
}

void announce(Speed speed) {
    record_speed(speed);
}
