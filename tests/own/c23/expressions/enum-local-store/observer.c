#include "api.h"

static_assert(_Generic(transition(0), int: 1, default: 0));

int main(void) {
    if (transition(0) != -13 || transition(1) != 19) return 1;
    if (transition(6) != -13 || transition(7) != 19) return 2;
    if (shadow(0) || shadow(1)) return 3;
    return replace(-7) != -7 || replace(11) != 11;
}
