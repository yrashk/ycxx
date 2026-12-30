// [expr.pre.incr]. In C++ the prefix result designates the updated byte.
// EXIT: 0
#include "api.h"
int main() {
    Counters c = {};
    unsigned char *p = &--c.byte;
    return p != &c.byte || *p != 255;
}
