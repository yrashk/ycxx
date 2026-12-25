// N3096 6.5.2.3, 6.5.2.4 and 6.5.3.1. Check the stored value separately from the result.
// EXIT: 0
#include "machine.h"

int main(void) {
    struct Machine m;
    m.before = 17;
    m.runs = -2;
    m.after = 29;
    if (m.runs++ != -2 || m.runs != -1) return 1;
    if (++m.runs != 0 || m.runs != 0) return 2;
    if (m.runs-- != 0 || m.runs != -1) return 3;
    if (--m.runs != -2 || m.runs != -2) return 4;
    m.runs--;
    if (m.runs != -3) return 5;
    return m.before != 17 || m.after != 29;
}
