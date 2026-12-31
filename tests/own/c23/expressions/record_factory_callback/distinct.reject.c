// N3096 6.2.7 and 6.8.6.4. The callback result and the enclosing result have different tags.
#include "api.h"
struct Other { int x; int y; };
struct Other bad(PairFactory make, int n) {
    return make(n);
}
//! error@5:12
