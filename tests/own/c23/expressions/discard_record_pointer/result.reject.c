// N3096 6.3.2.2. The cast produces no value for the integer return.
#include "api.h"
int bad(const struct Entry *entry) {
    return (void)entry; //! error:12
}
