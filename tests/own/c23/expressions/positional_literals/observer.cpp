extern "C" {
#include "api.h"
}

static int comparisons;
static int visits;
static Point *first;
static bool failed;

extern "C" int compare_points(Point *full, Point *partial) {
    ++comparisons;
    if (!full || !partial || full == partial)
        return 1;
    if (full->x != -19 || full->y != 43 || full->z != 37)
        return 2;
    if (partial->x != 43 || partial->y != 0 || partial->z != 0)
        return 3;
    return 0;
}

extern "C" void inspect_point(Point *point) {
    ++visits;
    if (visits == 1)
        first = point;
    else {
        if (point != first)
            failed = true;
        first = nullptr;
    }
    if (!point || point->x != 3 - visits || point->y != 0 || point->z != -7) {
        failed = true;
        return;
    }
    point->x = 51;
    point->y = 63;
    point->z = 87;
}

int main() {
    int result = compare(43);
    if (result)
        return result;
    if (comparisons != 1 || convert(237) != 237)
        return 4;
    return repeat(2) != 0 || visits != 2 || failed;
}
