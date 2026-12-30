// N3096 6.5.2.3 and 6.5.16. The receiver's const qualifier reaches the byte.
#include "api.h"
int bad(const struct Header *r, int i, unsigned long bits) {
    r->raw[i] = bits & 31UL; //! error:15
    return 0;
}
