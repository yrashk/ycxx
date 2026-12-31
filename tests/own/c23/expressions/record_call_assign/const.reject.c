// N3096 6.3.2.1 and 6.5.16. A const destination is not modifiable.
#include "api.h"
int bad(int n) {
    const struct Pair value = {3, 7};
    value = split(n);
    return value.right;
}
//! error@5:11
