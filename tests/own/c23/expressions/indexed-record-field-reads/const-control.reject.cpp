// [expr.ref] and [expr.ass]. The selected field is not modifiable.
#include "api.h"
int bad(const Chain *chain) {
    chain->entries[1].delta = 3; //! error
    return 0;
}
