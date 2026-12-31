// N3096 6.5.2.3 and 6.5.16. The receiver's const qualification reaches the element.
#include "tape.h"
int bad(const struct Tape *p, int i) {
    p->data[i] = 17;
    return 0;
}
//! error@4:16
