extern "C" {
#include "api.h"
}

int main() {
    if (move_by(West, 7) != -16 || move_by(East, 5) != 22) return 1;
    if (amplify(Low) != 0 || amplify(High) != 123) return 2;
    if (echo(East) != East || echo(West) != West) return 3;
    int stored = -1;
    if (save_band(High, &stored) != 13 || stored != 41) return 4;
    return save_band(Low, &stored) != 13 || stored != 0;
}
