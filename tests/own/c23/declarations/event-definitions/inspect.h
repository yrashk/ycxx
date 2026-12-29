#include "api.h"

int inspect(struct Event *original, struct Event *local) {
    if (original == local || original->change != -11) return 1;
    if (local->change != 6 || local->time != 17) return 2;
    local->time = 73;
    return original->time != 17;
}
