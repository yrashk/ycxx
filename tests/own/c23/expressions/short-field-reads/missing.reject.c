// N3220 6.5.3.4. A typedef spelling does not name a member.
#include "sample.h"
int lookup(const struct Sample *p, int i) {
    int value = p[i].Key; //! error:22
    return value;
}
