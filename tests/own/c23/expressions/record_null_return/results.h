#include "api.h"

Key *named_zero(void) {
    return 0;
}

const struct Key *named_null(void) {
    return nullptr;
}

Badge *anonymous_zero(void) {
    return 0UL;
}

BadgeRef anonymous_null(void) {
    return nullptr;
}
