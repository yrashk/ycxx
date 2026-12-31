// N3096 6.5.16.1 and 6.7.10. The elided child still requires integer values.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int *p) {
    return check_local(&(struct Frame){3, p, 7, 11}); //! error:43
}
