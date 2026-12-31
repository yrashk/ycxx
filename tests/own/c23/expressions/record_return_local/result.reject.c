// N3096 6.2.7 and 6.8.6.4. A named local retains its own tag at return.
#include "api.h"
struct Other { int x; int y; };
struct Other bad(int n) {
    struct Pair value = make_pair(n);
    return value;
}
//! error@6:12
