// N3096 6.5.16.1 and 6.8.6.4. The callback result type must also agree.
// FLAGS: -pedantic-errors
#include "api.h"
typedef long long (*Wide)(int);
Operation bad(Wide fn) {
    return fn; //! error:12
}
