// N3096 6.2.7 and 6.7.2.3. The incomplete tags denote distinct types.
#include "api.h"
struct Stamp;
Token *bad(struct Stamp *source) {
    return source; //! error:12
}
