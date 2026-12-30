// N3096 6.3.1.3, 6.5.16.1 and 6.7.2.2. Level is compatible with unsigned int here.
// EXIT: 0
#include "api.h"

int main(void) {
    Level level = Empty;
    level = -1;
    if (level <= 0) return 1;
    level = Full;
    return level != 61;
}
