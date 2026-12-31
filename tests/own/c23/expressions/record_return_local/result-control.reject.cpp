// [stmt.return]. There is no conversion between these two classes.
extern "C" {
#include "api.h"
}
struct Other { int x; int y; };
Other bad(int n) {
    Pair value = make_pair(n);
    return value; //! error
}
