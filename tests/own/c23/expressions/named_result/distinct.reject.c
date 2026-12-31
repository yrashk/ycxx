// N3096 6.2.7, 6.5.16.1 and 6.8.6.4. Identical members do not unify distinct tags.
#include "api.h"
struct Copy { int serial; int payload; };
Item *bad(struct Copy *source) {
    return source; //! error:12
}
