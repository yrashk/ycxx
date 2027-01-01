#include "level.h"
int main(void) {
    Reading x = initial;
    if (sizeof(x) != sizeof(short)) return 1;
    if (widen_level(x) != -32768) return 2;
    if (echo_level(Low) != -7) return 3;
    if (widen_level(echo_level(High)) != 13) return 4;
    if (widen_level(echo_level(Bottom)) != -32768) return 5;
    return 0;
}
