extern "C" {
#include "api.h"
}

static int calls;
static bool failed;

extern "C" void inspect(Reading *first, Sample *second) {
    ++calls;
    if (!first || !second || first == second ||
        first->channel != 7 || first->value != (calls == 1 ? -37 : 53) ||
        second->channel != 11 || second->value != 29)
        failed = true;
}

int main() {
    if (via_alias(-17) != -17 || via_tag(-17) != -17) return 1;
    if (via_alias(23) != 23 || via_tag(23) != 23) return 2;
    if (scoped(-31) != -31 || scoped(47) != 47) return 3;
    publish(-37);
    if (failed || calls != 1) return 4;
    publish(53);
    return failed || calls != 2;
}
