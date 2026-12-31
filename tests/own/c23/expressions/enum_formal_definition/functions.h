#include "api.h"

int move_by(Direction direction, int origin) {
    return origin + direction;
}

unsigned int amplify(Band level) {
    return level * 3U;
}

Bearing echo(Bearing direction) {
    return direction;
}

int save_band(Band level, int *out) {
    *out = level;
    return 13;
}
