// N3096 6.5.16.1 and 6.8.6.4. The local preserves the referent's const qualification.
#include "api.h"
struct Frame *bad(const Item *const *link) {
    const Item *result = *link;
    return result; //! error:12
}
