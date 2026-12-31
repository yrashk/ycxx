// [stmt.return]. The callback returns an unrelated class.
extern "C" {
#include "api.h"
struct Other { int x; int y; };
Other bad(PairFactory make, int n) {
    return make(n); //! error
}
}
