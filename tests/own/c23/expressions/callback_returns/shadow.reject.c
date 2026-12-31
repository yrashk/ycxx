// N3096 6.2.1 and 6.8.6.4. The integer parameter hides the function.
// FLAGS: -pedantic-errors
#include "api.h"
Operation bad(int advance) {
    return advance; //! error:12
}
