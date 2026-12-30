// N3096 6.2.7 and 6.5.2.2. Matching scalar arguments cannot repair a distinct record.
#include "api.h"
struct Other { int lane[6]; };
long long bad(Visit visit, struct Other other, long long seed) {
    return visit(other, 0, seed); //! error:18
}
