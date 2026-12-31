// N3096 6.5.16.1 and 6.8.6.4. Matching fields do not make these pointer types compatible.
#include "api.h"
BadgeRef bad(Key *source) {
    return source; //! error:12
}
