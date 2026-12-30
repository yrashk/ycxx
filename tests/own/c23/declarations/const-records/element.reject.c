// N3096 6.7.3 and 6.5.16. Applying const to an alias qualifies each element.
#include "api.h"
void replace(void) {
    const Entry rows[] = {{7, 11}};
    struct Pair other = {};
    rows[0] = other; //! error
}
