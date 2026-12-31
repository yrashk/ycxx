// N3096 6.7.6.3 and 6.8.6.4. The named function needs another argument.
// FLAGS: -pedantic-errors
#include "api.h"
int combine(int, int);
Operation bad(void) {
    return combine; //! error:12
}
