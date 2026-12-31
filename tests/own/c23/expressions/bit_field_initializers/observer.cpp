extern "C" {
#include "api.h"
}

static int calls;

extern "C" int observe(const Reading *positional, const Reading *empty,
                       const Reading *designated, const Reading *literal) {
    ++calls;
    // On the supported targets the low ten bits of 751 represent -273.
    int delta = calls == 1 ? -273 : -193;
    unsigned int code = calls == 1 ? 5 : 28;
    unsigned int scale = calls == 1 ? 69 : 124;
    if (positional->code != code || positional->delta != delta ||
        positional->scale != 113 || positional->end != -47) return 1;
    if (empty->code || empty->delta || empty->scale || empty->end) return 2;
    if (designated->code || designated->delta != delta ||
        designated->scale != scale || designated->end != 73) return 3;
    if (literal->code != code || literal->delta != -31 ||
        literal->scale != 89 || literal->end) return 4;
    return 0;
}

int main() {
    int result = submit(197, 751);
    if (result) return result;
    result = submit(124, -193);
    if (result) return result;
    return calls != 2;
}
