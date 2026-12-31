// N3096 6.5.16.1 and 6.7.10. A pointer cannot initialize an int.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int *p) {
    return (struct Point){1, p, 3}.y; //! error:30
}
