// N3096 6.5.16.1 and 6.7.10. A full copy replaces even the implicitly zeroed member.
// EXIT: 0
#include "api.h"

int main(void) {
    struct Change local = {13, 37};
    local = (struct Change){29};
    return local.delta;
}
