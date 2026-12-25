// N3220 6.5.3.4, 6.5.17.1 and 6.5.17.3. Check the result and stored field separately.
// EXIT: 0
#include "machine.h"

int main(void) {
    struct Machine m;
    m.before = 17;
    m.total = 7;
    m.after = 29;
    if ((m.total *= 5) != 35 || m.total != 35) return 1;
    if ((m.total %= 9) != 8 || m.total != 8) return 2;
    if ((m.total -= 3) != 5 || m.total != 5) return 3;
    if ((m.total <<= 3) != 40 || m.total != 40) return 4;
    if ((m.total >>= 2) != 10 || m.total != 10) return 5;
    if ((m.total &= 6) != 2 || m.total != 2) return 6;
    if ((m.total ^= 7) != 5 || m.total != 5) return 7;
    if ((m.total |= 3) != 7 || m.total != 7) return 8;
    return m.before != 17 || m.after != 29;
}
