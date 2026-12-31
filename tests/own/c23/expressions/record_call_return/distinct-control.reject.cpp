// [stmt.return]. The destination class has no conversion from Pair.
extern "C" {
#include "api.h"
}
struct Point { int x; int y; };
Point bad(int n) {
    return make_pair(n); //! error
}
