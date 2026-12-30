// N3096 6.3.1.3 and 6.7.2.2. Level is compatible with unsigned int on these targets.
// EXIT: 0
#include "api.h"

int main(void) {
    Level current = -1;
    return current <= 0;
}
